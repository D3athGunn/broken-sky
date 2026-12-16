#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSAnimCost.generated.h"

class ACharacter;
class USkeletalMeshComponent;

/**
 * How often a body the game saves on is posed (AI players, people, creatures, others' mounts): the engine's update
 * rate optimisation, with the game's own numbers (task ai-001, 2 Dec 2026).
 *
 * Until then the engine's own numbers stood: a hero-sized body was posed every frame only within about 2.4 m of the
 * camera, every second frame to 3.4 m and every third frame beyond. The engine fills the skipped frames in between
 * the last two poses, so the body trailed a few frames behind itself; and a far AI player's body was also PLACED
 * only twenty times a second (UBSAIPlayerSettings::CheapHz), which the picture's motion blur smeared. Now a body
 * is posed every frame as far as it is clearly seen, and a far AI player is carried on along its way every frame
 * between two placings (ABSAIPlayerController::CarryKinematic).
 *
 * The distances are for a body BodyRadius big seen through a camera of FieldOfView: the engine decides by the size
 * on the screen, so a bigger body (a rider on his mount) is posed every frame from further off, and a spyglass
 * brings every body nearer. All the skinned meshes of one actor share the decision, so a rider and his mount skip
 * the same frames.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: how often far bodies are posed"))
class BROKENSKY_API UBSAnimCostSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSAnimCostSettings* Get() { return GetDefault<UBSAnimCostSettings>(); }

	/** Posed every frame within this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Pose", meta = (ClampMin = "100", Units = "cm"))
	float EveryFrameWithin = 7000.f;

	/** Posed every second frame within this distance, every third beyond. */
	UPROPERTY(EditAnywhere, Config, Category = "Pose", meta = (ClampMin = "100", Units = "cm"))
	float SecondFrameWithin = 13000.f;

	/** The frames between two poses are filled in between them (the engine's own way, and as it was before). Off: the body stands in its last pose. */
	UPROPERTY(EditAnywhere, Config, Category = "Pose")
	bool bFillSkippedFrames = true;

	/** A body nobody sees that is posed all the same (a montage runs on it) is posed every so many frames. */
	UPROPERTY(EditAnywhere, Config, Category = "Pose", meta = (ClampMin = "1", ClampMax = "8"))
	int32 UnseenFrames = 4;

	/** The size of the body the distances are for: the radius of a hero's bounds on foot. */
	UPROPERTY(EditAnywhere, Config, Category = "Pose", meta = (ClampMin = "10", Units = "cm"))
	float BodyRadius = 110.f;

	/** The game camera's field of view, side to side, on a 16:9 picture. */
	UPROPERTY(EditAnywhere, Config, Category = "Pose", meta = (ClampMin = "10", ClampMax = "170", Units = "deg"))
	float FieldOfView = 80.f;
};

struct BROKENSKY_API FBSAnimCost
{
	/** bLowerWhenFar: the body is posed less often the smaller it is on the screen, by the settings; false: every frame. */
	static void Apply(USkeletalMeshComponent* Mesh, bool bLowerWhenFar);

	/**
	 * A hero whom another machine moves, on a player's own machine (piece MM, 14 Dec 2026): what an AI player's body saves
	 * in single player (ABSAIPlayerController). His camera and its arm do nothing here, so they do not tick; he is posed
	 * while he is drawn, and less often the smaller he is on the screen (UBSAnimCostSettings: every frame as far as he is
	 * clearly seen). His clips run on while nobody sees him, so he comes back into view in the middle of what he does.
	 * bSave false: the hero is this player's own after all, and everything is as he is made.
	 */
	static void SaveOnOthersHero(ACharacter* Hero, bool bSave);

	/** The engine's measure of a body's size on the screen (its "distance factor") at this distance, by the settings. */
	static float FactorAt(float Distance);

	/** One line about a mesh for tests: its factor, the frames between two poses, whether the skipped ones are filled in. */
	static FString Describe(const USkeletalMeshComponent* Mesh);
};
