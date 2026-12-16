#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSWaterTypes.h"
#include "BSSwimComponent.generated.h"

class ACharacter;
class IBSHeroPawn;
class AController;
class USkeletalMesh;

/** How he went afloat. */
UENUM(BlueprintType)
enum class EBSSwimEntry : uint8
{
	None,
	/** He walked in until the water reached his swim line. */
	Waded,
	/** Out of the air: a jump, a fall. */
	Fell,
	/** A glide ended on the water. */
	Glided,
	/** The water was too deep for his mount. */
	MountLeft
};

/** Why a swim ended. */
UENUM(BlueprintType)
enum class EBSSwimEnd : uint8
{
	None,
	/** The bed came up under him: he stands and wades on. */
	Stood,
	/** The water ended where he was (a test's pool has an edge; he was taken somewhere dry). */
	NoWater,
	/** Something else took his body (a teleport, a revival, a mount). */
	Moved
};

/**
 * Water, as a part of every hero (the player's and the AI players'): wading, swimming at the surface, and what a
 * rider's mount does at the deep.
 *
 * The water is the world's (UBSMoveSubsystem::WaterAt): a level at his X and Y, where he is between a water's banks.
 * Its depth at him is that level less his feet. Up to his swim line he walks on the bed, slower the deeper. From
 * the swim line on he is afloat: a governed flight, as a glide is a governed fall. The hero goes into the engine's
 * flying mode (no gravity, the engine's own sweep and slide), the keys push him through MoveByFacing as on land at
 * the swim's speeds, and this component, ticked just before the movement component, holds his feet at the swim
 * line under the surface, carries him with the current and keeps him from the lip of a fall. Where the bed comes
 * up under him he stands again.
 *
 * The swim line goes by the body: a share of the height of its head joint. It is both the depth at which wading
 * becomes swimming and how deep the float holds him, so nothing jumps when he goes afloat.
 *
 * Distances are centimetres, speeds centimetres a second, angles degrees, times seconds.
 * The design and the contracts with the other lanes: agents/reports/MOVE.md, section 0.
 */
UCLASS(ClassGroup = (BrokenSky), meta = (BlueprintSpawnableComponent))
class BROKENSKY_API UBSSwimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSSwimComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ------------------------------------------------------------------ what others read

	/** Afloat. He does not fight, calls no mount, makes no steps. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	bool IsSwimming() const { return bSwimming; }

	/** On the bed in water deep enough to slow him. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	bool IsWading() const { return !bSwimming && WaterDepth >= WadeFromDepth; }

	/** His feet are under a water's surface. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	bool IsInWater() const { return bInWater; }

	/** Centimetres of water at his feet; 0 dry. Afloat it is his swim line. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	float GetWaterDepth() const { return WaterDepth; }

	/** The depth at which this body goes afloat, and how far under the surface the float holds its feet. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	float GetSwimLine() const;

	/** 0 dry or in the shallows, 1 at the swim line and afloat: how deep he wades (for the animation). */
	UFUNCTION(BlueprintPure, Category = "Swim")
	float GetWadeShare() const;

	/** The water's level where he is, if he is between a water's banks (he may be over it: on a bridge, in the air). */
	bool GetWaterUnder(float& OutSurfaceZ) const;

	/** The name of the water he is in or over; None. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	FName GetWater() const { return bSampleWater ? Sample.Water : FName(); }

	/** Centimetres along the stream to the lip of its fall; below 0: no fall, or no water here. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	float GetDistanceToLip() const { return bSampleWater ? Sample.DistanceToLip : -1.f; }

	/** True while the water holds him at the line above a lip. */
	UFUNCTION(BlueprintPure, Category = "Swim")
	bool IsHeldAtLip() const { return bHeld; }

	/** How he went afloat the last time, and why that swim ended (None while he swims). */
	EBSSwimEntry GetEntry() const { return Entry; }
	EBSSwimEnd GetLastEnd() const { return LastEnd; }

	/** Share of the top speed on the bed in this depth: 1 dry and in the shallows, less the deeper; for a rider by his mount's legs. */
	float GetWadeSpeedShare() const;

	/** The top speed afloat for these keys (forward and right, each -1 to 1). */
	float GetSwimSpeedFor(float Forward, float Right) const;

	/** Share of the on-foot key turn rate afloat, and how fast the body follows its facing. */
	float GetTurnRateShare() const { return TurnRateShare; }
	float GetTurnSmoothing() const { return TurnSmoothing; }

	/** Where the forward stroke and the backing are in their loops, in seconds of their clips: the mixer reads them. */
	float GetStrokeTime() const { return StrokeTime; }
	float GetBackTime() const { return BackTime; }

	/** True while the pose comes blending out of the air (a shorter blend into the swim). */
	bool CameOutOfTheAir() const { return Entry == EBSSwimEntry::Fell || Entry == EBSSwimEntry::Glided; }

	/** The highest the player's look may go just now (the camera is kept over the water); 90 when nothing holds it. */
	float GetCameraPitchLimit() const { return CameraLimit; }

	/** One line for tests and the log. */
	FString Describe() const;

	static const TCHAR* EntryWord(EBSSwimEntry Entry);
	static const TCHAR* EndWord(EBSSwimEnd End);

	/** Every hero's own water events; the world's relay is UBSMoveSubsystem::OnWaterEvent. */
	FBSWaterEventDelegate OnWaterEvent;

	// ------------------------------------------------------------------ tuning

	/** The swim line: this share of the height of the head joint over the feet in the body's reference pose (170 cm on
	 *  the light elf man, whose line is 120; 146 on the human woman, 177 on the orc man, 165 on the draconid man). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Line", meta = (ClampMin = "0", ClampMax = "1"))
	float SwimLineShare = 0.706f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Line")
	FName HeadBone = TEXT("Head");

	/** For a body with no such bone, and the limits for every body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Line", meta = (ClampMin = "0", Units = "cm"))
	float DefaultSwimLine = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Line", meta = (ClampMin = "0", Units = "cm"))
	float MinSwimLine = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Line", meta = (ClampMin = "0", Units = "cm"))
	float MaxSwimLine = 132.f;

	/** Where the bed is this much less than the swim line under the surface, a swimmer stands again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Line", meta = (ClampMin = "0", Units = "cm"))
	float StandBand = 12.f;

	/** Wading: full speed up to this depth, then slower in a line down to WadeSlowestShare at the swim line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Wading", meta = (ClampMin = "0", Units = "cm"))
	float WadeFromDepth = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Wading", meta = (ClampMin = "0", ClampMax = "1"))
	float WadeSlowestShare = 0.55f;

	/** A mount wades: full speed up to MountWadeFromDepth at its hooves, down to MountSlowestShare at MountSwimDepth; deeper it leaves its rider. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Wading", meta = (ClampMin = "0", Units = "cm"))
	float MountWadeFromDepth = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Wading", meta = (ClampMin = "0", Units = "cm"))
	float MountSwimDepth = 125.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Wading", meta = (ClampMin = "0", ClampMax = "1"))
	float MountSlowestShare = 0.6f;

	/** Afloat: forward, backwards, sideways. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float SwimSpeed = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float SwimBackSpeed = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float SwimSideSpeed = 270.f;

	/** How fast he gets to his speed and loses it with no key, cm/s a second; and how fast his way turns to where the keys point (as the ground's friction does on foot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0"))
	float SwimAcceleration = 720.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0"))
	float SwimBraking = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0"))
	float SwimFriction = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0", ClampMax = "1"))
	float TurnRateShare = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Speeds", meta = (ClampMin = "0"))
	float TurnSmoothing = 300.f;

	/** Out of the air he is afloat once his feet are this far under the surface (a glide: GlideEnterDepth), if the water there is deep enough to swim. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0", Units = "cm"))
	float EnterKneeDepth = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0", Units = "cm"))
	float GlideEnterDepth = 5.f;

	/** What the water leaves of his speed down when he comes out of the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxPlungeSpeed = 800.f;

	/** Over his float line he sinks to it (a pull down and a drag); under it the water lifts him (a spring and its damping). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0"))
	float SinkPull = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0"))
	float SinkDrag = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0"))
	float FloatSpring = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Float", meta = (ClampMin = "0"))
	float FloatDamping = 9.f;

	/** The lip of a fall (light-005): from LipWarnDistance above it the player is told, and the current grows towards
	 *  the lip to LipPullScale times the stream's own. LipHoldDistance above the lip is the boom's line: nobody above it
	 *  swims or drifts further down; one up to LipHoldBand past it is put back onto it at LipPushSpeed. One further
	 *  down (afloat from the bank between the boom and the lip) is carried over the lip into the pool below. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "0", Units = "cm"))
	float LipWarnDistance = 6000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "0", Units = "cm"))
	float LipHoldDistance = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "0", Units = "cm/s"))
	float LipPushSpeed = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "1"))
	float LipPullScale = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "0", Units = "cm"))
	float LipHoldBand = 150.f;

	/** A move of this much or more in one frame is a teleport, not swimming: the side of the boom he is on is decided
	 *  again after it (swimming, 360 cm/s, and the plateau river's current at the lip, 2.5 times 80 cm/s, make 560 cm/s:
	 *  under 60 cm in a frame even at 10 frames a second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "50", Units = "cm"))
	float BoomJumpCm = 300.f;

	/** One whose swim ends for want of water this close to a lip went over it: the water throws him out from the lip
	 *  so that he falls clear of the cliff into the fall's pool (zone_data.json, falls.pool_cm). Without it he dropped
	 *  onto the rock under the lip, and where the rock sent him decided where he came down: in the pool once, 20 m past
	 *  it in the shallows another time (light-005, swim_falls). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Lip", meta = (ClampMin = "0", Units = "cm"))
	float LipOverBand = 500.f;

	/** The player's camera stays this far over the water, and its pivot is this much higher while he is afloat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Camera", meta = (ClampMin = "0", Units = "cm"))
	float CameraClearance = 25.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Camera", meta = (Units = "cm"))
	float CameraRise = 25.f;

	/** How fast the look is brought up when the camera comes over water (higher is snappier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Camera", meta = (ClampMin = "0"))
	float CameraPitchEase = 6.f;

	/** A ripple this often while he moves in water, and this often at rest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Events", meta = (ClampMin = "0.05", Units = "s"))
	float RippleMovingSeconds = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Events", meta = (ClampMin = "0.05", Units = "s"))
	float RippleRestSeconds = 1.5f;

	/** Until the animation has its swim clips (the mixer's bSwimLayer): a stroke's length and when in it the pull begins,
	 *  and how far the stride is laid forward at the surface at StandInFullSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Stand-in", meta = (ClampMin = "0.1", Units = "s"))
	float StandInStrokeSeconds = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Stand-in", meta = (ClampMin = "0", Units = "s"))
	float StandInStrokeAt = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Stand-in", meta = (ClampMin = "0", ClampMax = "90"))
	float StandInBodyPitch = 65.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Stand-in", meta = (ClampMin = "1", Units = "cm/s"))
	float StandInFullSpeed = 250.f;

	/** Log a line of the water twice a second while he is in it (LogBrokenSky). The test command BSSwimLog sets it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swim|Debug")
	bool bLogSwim = false;

private:
	/** The hero who swims, as a character and as a hero's body (null if the owner is no hero). */
	ACharacter* GetHero() const;
	IBSHeroPawn* GetHeroBody() const;

	/** The owner's mount, glide, camera and camera arm, found once (asked every frame). */
	class UBSMountComponent* GetOwnMount() const;
	class UBSGlideComponent* GetOwnGlide() const;
	class UCameraComponent* GetOwnCamera() const;
	class USpringArmComponent* GetOwnBoom() const;
	mutable TWeakObjectPtr<class UBSMountComponent> OwnMount;
	mutable TWeakObjectPtr<class UBSGlideComponent> OwnGlide;
	mutable TWeakObjectPtr<class UCameraComponent> OwnCamera;
	mutable TWeakObjectPtr<class USpringArmComponent> OwnBoom;
	void BeginSwim(EBSSwimEntry How);
	void EndSwim(EBSSwimEnd Why, bool bSetMode = true);
	void TickSwim(float DeltaTime, float Depth);
	/** The stroke's place in its loop by the water covered, and an event at each pull. */
	void TickStroke(float DeltaTime);
	/**
	 * Online, a hero another machine moves (FBSNet::IsNetDriven): his own client floats and carries him. Here he is
	 * afloat while the network has him in the swim's way of moving (the engine's flight), and nothing moves him: the
	 * water where he is is read for the wade, the splash and the rings, and the stroke goes by the way he covers.
	 */
	void TickNetDriven(float DeltaTime);
	bool bNetWasFalling = false;
	void TickCamera(float DeltaTime);
	void TickStandIn(float DeltaTime);
	void Emit(EBSWaterEvent Kind, float Strength, const TCHAR* Why = nullptr);
	bool HasSwimClips() const;

	bool bSwimming = false;
	bool bInWater = false;
	bool bSampleWater = false;
	bool bHeld = false;
	bool bWarned = false;
	/** Which side of a fall's boom he swims on (light-005, the judge's read): 0 not yet known, 1 above it (held), -1
	 *  below it (carried over the lip). Decided when he first comes near a lip in a swim, and again after a jump that
	 *  no swimming makes (a teleport): never because something pushed him a little past the line. */
	int8 BoomSide = 0;
	/** How far the lip was in the swim's last frame (below 0: this water has no lip). */
	float LastLipDistance = -1.f;
	/** He went over a lip: thrown out towards the fall's pool. */
	void ThrowOverLip();
	float WaterDepth = 0.f;
	FBSWaterSample Sample;
	float CheckLeft = 0.f;
	float PlungeSpeed = 0.f;
	EBSSwimEntry Entry = EBSSwimEntry::None;
	EBSSwimEntry NextEntry = EBSSwimEntry::None;
	EBSSwimEnd LastEnd = EBSSwimEnd::None;
	float SwimSeconds = 0.f;
	float SwumLength = 0.f;
	float DriftLength = 0.f;
	float DeepestPlunge = 0.f;
	FVector StartLocation = FVector::ZeroVector;
	FVector LastLocation = FVector::ZeroVector;
	float SavedMaxAcceleration = 2600.f;
	float SavedBrakingFlying = 0.f;
	float SavedMaxFlySpeed = 600.f;
	float RippleLeft = 0.f;
	float StrokeTime = 0.f;
	float BackTime = 0.f;
	float LogLeft = 0.f;

	// The body's own place on the capsule while the stand-in lays it forward.
	FVector RestMeshLocation = FVector::ZeroVector;
	FQuat RestMeshRotation = FQuat::Identity;
	bool bMeshTilted = false;
	float BodyPitch = 0.f;

	// The player's look: its own upper limit, and the one the water sets.
	bool bPitchSaved = false;
	float OwnPitchMax = 89.9f;
	float CameraLimit = 90.f;
	float CameraOver = 0.f;
	int32 CameraHint = -1;

	/** The controller this component ticks after. */
	TWeakObjectPtr<AController> TickAfter;

	mutable TWeakObjectPtr<const USkeletalMesh> LineMesh;
	mutable float SwimLine = 120.f;
	mutable float HeadHeight = 0.f;
};
