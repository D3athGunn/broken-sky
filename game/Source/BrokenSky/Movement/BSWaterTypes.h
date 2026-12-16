#pragma once

#include "CoreMinimal.h"
#include "BSWaterTypes.generated.h"

class ACharacter;

/** What happened between a hero and the water: for the sound, the effects and the log. */
UENUM(BlueprintType)
enum class EBSWaterEvent : uint8
{
	/** His feet went under the surface: he waded in, jumped or fell in, a glide ended on the water. */
	Enter,
	/** The last of the water left his feet. */
	Leave,
	/** He went afloat. */
	SwimBegan,
	/** He stands again, or the water ended under him. */
	SwimEnded,
	/** One stroke of the swim: the hands begin the pull. */
	Stroke,
	/** A ring on the surface where he is: often while he moves in water, seldom at rest. */
	Ripple,
	/** The water was too deep for his mount: it left, he is in the water. */
	MountLeft,
	/** A swimmer came within the warning distance of the lip of a fall. */
	LipWarning,
	/** A swimmer reached the line above the lip that nobody swims or drifts past. */
	LipHeld
};

/** One event of the water. Location is on the surface: the hero's X and Y, the water's level as Z. */
USTRUCT(BlueprintType)
struct FBSWaterReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Water")
	TObjectPtr<ACharacter> Hero;

	UPROPERTY(BlueprintReadOnly, Category = "Water")
	EBSWaterEvent Kind = EBSWaterEvent::Enter;

	UPROPERTY(BlueprintReadOnly, Category = "Water")
	FVector Location = FVector::ZeroVector;

	/** 0 to 1: how hard (a splash), how fast (a ripple, a stroke). */
	UPROPERTY(BlueprintReadOnly, Category = "Water")
	float Strength = 0.f;

	/** Centimetres of water at his feet. */
	UPROPERTY(BlueprintReadOnly, Category = "Water")
	float Depth = 0.f;

	/** His speed over the ground, cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "Water")
	float Speed = 0.f;

	/** The water's name: river_plateau, river_rift, mill_stream; a test's pool or stream. */
	UPROPERTY(BlueprintReadOnly, Category = "Water")
	FName Water;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FBSWaterEventDelegate, const FBSWaterReport& /*Report*/);

/** The water at an X, Y of the world (UBSMoveSubsystem::WaterAt). Heights are the caller's to compare. */
struct FBSWaterSample
{
	/** The point lies between the banks of a water. */
	bool bWater = false;

	/** The water's level there. */
	float SurfaceZ = 0.f;

	/** The way the water runs, a unit vector over the ground; zero in still water. */
	FVector2D Flow = FVector2D::ZeroVector;

	/** How fast it carries a swimmer, cm/s, before anything a lip does to it. */
	float CurrentSpeed = 0.f;

	/** Centimetres along the stream from here to the lip of its fall; below 0: this water has no fall. */
	float DistanceToLip = -1.f;

	/** Centimetres from the stream's middle; positive on the right bank's side, looking the way the water runs. */
	float Across = 0.f;

	FName Water;

	/** Where to look first the next time (the subsystem's own). */
	int32 Hint = -1;

	/** With no water here: centimetres over the ground to where one may be (0: look again at once). */
	float DistanceToWater = 0.f;
};
