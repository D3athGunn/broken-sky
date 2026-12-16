#pragma once

#include "CoreMinimal.h"
#include "BSMountTypes.generated.h"

/**
 * One mount, as text in Config/DefaultGame.ini ([/Script/BrokenSky.BSGameSettings], +Mounts=(...)).
 * Distances are centimetres, speeds centimetres a second, times seconds.
 */
USTRUCT(BlueprintType)
struct FBSMountSpec
{
	GENERATED_BODY()

	/** Short id used by code and the console: RidingHorse, WhiteStag, WarBoar, Wyrmling, DuskLizard, RiftStrider. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FText DisplayName;

	/** The mount's skeletal mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	FSoftObjectPath Mesh;

	/** The mount's animation Blueprint class (a child of BSMountAnimInstance). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount", meta = (MetaClass = "/Script/Engine.AnimInstance"))
	FSoftClassPath AnimClass;

	/** Socket on the mount's skeleton where the rider's mesh is attached. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FName RiderSocket = TEXT("RiderSocket");

	/** The mount's mesh relative to the ground point under the capsule (most meshes need yaw -90). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FVector MeshLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FRotator MeshRotation = FRotator(0.f, -90.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float MeshScale = 1.f;

	/** The rider's mesh relative to the socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FVector RiderLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FRotator RiderRotation = FRotator::ZeroRotator;

	/** Top speed. A hero on foot runs 600. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float GallopSpeed = 1150.f;

	/** Speed walking backwards, as a share of the gallop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float BackwardSpeedShare = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float Acceleration = 1600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float BrakingDeceleration = 1800.f;

	/** Share of the on-foot turn rate: a mount comes round slower. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float TurnRateShare = 0.7f;

	/** How fast the body turns to its facing, degrees a second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float TurnSmoothing = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float JumpZVelocity = 640.f;

	/** The capsule while mounted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float CapsuleRadius = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float CapsuleHalfHeight = 120.f;

	/** The camera pulls back by this factor and its pivot rises by CameraRise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float CameraDistanceScale = 1.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float CameraRise = 70.f;

	/** Seconds the hero takes to get on and to get off (the clips are played to fit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float MountSeconds = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float DismountSeconds = 0.6f;

	/** How far to the hero's right the mount stands when it arrives: he gets on from its left side. It must match
	 *  the MountUp and Dismount clips, which are made to the mount's own width. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	float MountSideStep = 62.f;

	/** The rider's own riding clips on this mount: a name of the hero animation Blueprint's RideSetNames (its builder
	 *  writes them, "WarBoar" the first). None rides the shared set, which was made on the riding horse. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "Mount")
	FName RideSet;
};
