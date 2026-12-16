#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "BSGlideComponent.generated.h"

class ACharacter;
class IBSHeroPawn;
class USceneComponent;
class UStaticMeshComponent;
struct FHitResult;

/** Why a glide ended. Only Landed is a landing on his feet: the one the quests count. */
UENUM(BlueprintType)
enum class EBSGlideEnd : uint8
{
	None,
	/** Ground he can stand on. */
	Landed,
	/** The wing was closed in the air (Space again, a test command, his owner's code). */
	Closed,
	/** A wall, head on. */
	Wall,
	/** The water's surface (when swimming is in the game). */
	Water,
	/** He died in the air. */
	Dead,
	/** He was taken somewhere else (a teleport). */
	Moved
};

/** A glide that is over: what the quests, the sound and the log are told. Places are ids of the design (pl_the_leap); None outside every place. */
USTRUCT(BlueprintType)
struct FBSGlideReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	TObjectPtr<ACharacter> Hero;

	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	EBSGlideEnd Reason = EBSGlideEnd::None;

	/** Where the wing opened and where the glide ended: the capsule's middle. */
	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	FVector StartLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	FVector EndLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	FName StartPlace;

	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	FName EndPlace;

	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	float Seconds = 0.f;

	/** Centimetres flown over the ground, along the track. */
	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	float TrackLength = 0.f;

	/** Centimetres of height lost from the opening to the end. */
	UPROPERTY(BlueprintReadOnly, Category = "Glide")
	float Drop = 0.f;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FBSGlideBeganEvent, ACharacter* /*Hero*/, const FVector& /*Location*/, FName /*PlaceId*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FBSGlideEndedEvent, const FBSGlideReport& /*Report*/);

/**
 * Gliding, as a part of every hero (the player's and the AI players').
 *
 * A glide is a governed fall: the hero stays in the engine's falling mode with gravity off, and this component,
 * ticked just before the movement component, writes his velocity every frame. The engine's own fall then sweeps the
 * capsule, slides him along walls and lands him on walkable ground, and everything that asks "is he in the air"
 * (the animation, the mount's refusal, the landing sound) goes on being right.
 *
 * The wing flies itself: 18 m/s forward at a sink of 1.2 m/s with no key (15 to 1, the best glide), a dive with the
 * forward key, a flare with the back key, and a flare by itself close over the ground. Steering turns the heading at
 * a limited rate and banks him; a turn costs no height.
 *
 * Distances are centimetres, speeds centimetres a second, angles degrees, times seconds.
 * The design and the contracts with the animation and gear lanes: agents/reports/MOVE.md.
 */
UCLASS(ClassGroup = (BrokenSky), meta = (BlueprintSpawnableComponent))
class BROKENSKY_API UBSGlideComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSGlideComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ------------------------------------------------------------------ what other systems call

	/** He owns a glider (the item, or the trainer's quest lends it): Space in the air opens it. Nothing of it shows
	 *  until then: a hero's back is full of what he carries, and the wing unfurls from the bar in his hands. */
	UFUNCTION(BlueprintCallable, Category = "Glide")
	void SetHasGlider(bool bHas);

	UFUNCTION(BlueprintPure, Category = "Glide")
	bool HasGlider() const { return bHasGlider; }

	/** Show the folded glider on the back of someone whose back is free (the trainer, an AI player with nothing stowed there). */
	UFUNCTION(BlueprintCallable, Category = "Glide")
	void SetGliderCarried(bool bCarried);

	UFUNCTION(BlueprintPure, Category = "Glide")
	bool IsGliding() const { return bGliding; }

	/** Open the wing now. False, with the reason in OutWhyNot, if he may not: no glider, on the ground, on a mount, too low, dead. */
	bool BeginGlide(FString* OutWhyNot = nullptr);

	/** Close the wing in the air: he falls. */
	UFUNCTION(BlueprintCallable, Category = "Glide")
	void EndGlide() { Finish(EBSGlideEnd::Closed); }

	/** The swim's word: his feet reached water deep enough to swim. The wing closes, the glide ends with the reason Water. */
	void EndInWater() { Finish(EBSGlideEnd::Water); }

	/** True while this component holds the body off its own place on the capsule (the glide's tilt, easing out after it). */
	bool IsBodyTilted() const { return bMeshTilted; }

	/** The Space key in the air: opens the wing, or closes it. False if the key did nothing here (on the ground: it is the jump). */
	bool ToggleFromKey();

	/**
	 * For an AI player or a test: get into the air and open the wing. In the air: opens now. On the ground: a running
	 * jump along his facing, and for LaunchWaitSeconds the wing opens the moment he is in the air and high enough over
	 * what is under him: stand him at an edge facing out, or walk him off it. False if he has no glider or sits on a mount.
	 */
	UFUNCTION(BlueprintCallable, Category = "Glide")
	bool Launch();

	/**
	 * Steer by itself to a point of the world, turning at the wing's own rate and diving when the point lies under the
	 * cruise's slope. Z is the height to arrive at (the ground there). Only while he glides or a Launch waits for its
	 * drop: false, and nothing is kept, otherwise. The course ends with the glide.
	 */
	UFUNCTION(BlueprintCallable, Category = "Glide")
	bool SteerTo(FVector Point);

	/** The same along several points in order; the last one is where he comes down. A point counts as passed within WaypointRadius. */
	bool SteerAlong(const TArray<FVector>& Points);

	/** Give the steering back to whoever holds the keys. */
	UFUNCTION(BlueprintCallable, Category = "Glide")
	void StopSteering();

	UFUNCTION(BlueprintPure, Category = "Glide")
	bool IsSteeringItself() const { return SteerPoints.Num() > 0; }

	/** The keys of this frame while gliding: forward 1 dives, -1 flares; right 1 turns right. The hero passes them on from MoveByFacing. */
	void SetInput(float Forward, float Right);

	/**
	 * Online, for a hero another machine moves (FBSNet::IsNetDriven): he glides, or his glide is over, because the
	 * network says so (Net/BSNetHeroComponent.h). His own client flies the wing; here nothing writes his speed, looks
	 * for the ground or ends the glide: the wing is shown, the body is tilted, and the animation reads IsGliding and
	 * the shares below. Such a hero never opens or closes a wing by himself.
	 */
	void SetGlideFromNet(bool bOn, EBSGlideEnd Reason);

	/** The same hero's bank (-1 left to 1 right), dive and flare (0 to 1) as his own client flies them. */
	void SetPoseFromNet(float BankShare, float InDiveShare, float InFlareShare);

	// ------------------------------------------------------------------ what others read

	/** The yaw he flies along. The hero's body follows it while he glides. */
	float GetHeading() const { return Heading; }

	/** Degrees a second the heading may turn. */
	float GetMaxTurnRate() const { return MaxTurnRate; }

	/** Share of the on-foot key turn rate while gliding (the controller's A and D). */
	float GetTurnRateShare() const { return KeyTurnRateShare; }

	/** Speed through the air, forward and down together. */
	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetAirSpeed() const { return FMath::Sqrt(FMath::Square(ForwardSpeed) + FMath::Square(SinkSpeed)); }

	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetForwardSpeed() const { return ForwardSpeed; }

	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetSinkSpeed() const { return SinkSpeed; }

	/** Centimetres from his feet down to what a hero can stand on; ProbeDepth if nothing is there. Measured while gliding. */
	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetHeightOverGround() const { return HeightOverGround; }

	/** Bank as a share of the full bank, -1 (left) to 1 (right). */
	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetBankShare() const { return MaxBank > 0.f ? FMath::Clamp(Bank / MaxBank, -1.f, 1.f) : 0.f; }

	/** 0 to 1: how much of the dive, of the flare shows now (the flare also rises by itself near the ground). */
	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetDiveShare() const { return DiveShare; }

	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetFlareShare() const { return FlareShare; }

	/** Seconds since the wing opened, 0 when not gliding. */
	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetGlideSeconds() const { return bGliding ? GlideSeconds : 0.f; }

	/** True while the open wing shows: from the opening clip's open_s, spreading, to the landing clip's fold_s and its furl. */
	bool IsWingOpen() const { return WingSpread > 0.f; }

	/** 0 furled and gone, 1 spread. */
	UFUNCTION(BlueprintPure, Category = "Glide")
	float GetWingSpread() const { return WingSpread; }

	/** The glide that ended last (Reason None: none yet). */
	const FBSGlideReport& GetLastReport() const { return LastReport; }

	/** One line for tests and the log. */
	FString Describe() const;

	/** The word the log uses for an ending: landed, closed, wall, water, dead, moved. */
	static const TCHAR* EndWord(EBSGlideEnd Reason);

	/** Every hero's own events; the world's relay is UBSMoveSubsystem (OnGlideBegan, OnGlideEnded). */
	FBSGlideBeganEvent OnGlideBegan;
	FBSGlideEndedEvent OnGlideEnded;

	// ------------------------------------------------------------------ tuning

	/** With no key: forward and down. 1800 and 120 are 15 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float CruiseSpeed = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float CruiseSink = 120.f;

	/** With the forward key held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float DiveSpeed = 2600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float DiveSink = 520.f;

	/** With the back key held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float FlareSpeed = 1300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float FlareSink = 110.f;

	/** Close over the ground he flares by himself to these, whatever the keys say. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float LandingSpeed = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float LandingSink = 90.f;

	/** Under this height over the ground the landing flare begins; it is full at half of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm"))
	float LandingFlareHeight = 350.f;

	/** The last of the landing: under TouchFlareHeight he flares hard, to a walk's pace at the touch, so the landing
	 *  clip's two short steps are all the ground his boots need. Full at half the height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float TouchSpeed = 280.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm/s"))
	float TouchSink = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0", Units = "cm"))
	float TouchFlareHeight = 130.f;

	/** How fast the forward speed follows in that last flare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0"))
	float TouchEase = 4.5f;

	/** How fast the speeds follow the keys (higher is snappier): about a second from cruise to a dive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Speeds", meta = (ClampMin = "0"))
	float SpeedEase = 2.2f;

	/** How fast the fall is caught when the wing opens: its speed down is eased to the glide's at this rate for OpenSeconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0"))
	float OpenSinkEase = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "s"))
	float OpenSeconds = 0.35f;

	/** When the wing begins to spread (the opening clip's open_s: the mixer's GlideOpenSwitch is used when the clips are in). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "s"))
	float OpenSwitchSeconds = 0.15f;

	/** Seconds the wing takes to spread from the bar, and to furl and be gone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "s"))
	float SpreadSeconds = 0.2f;

	/** How long after the touch of a landing the wing begins to furl (with the clips in: the landing clip's fold_s less its touch_s, from the mixer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Ending", meta = (ClampMin = "0", Units = "s"))
	float LandFoldSeconds = 0.25f;

	/** The wing opens only this high over what is under his feet: a jump on flat ground rises about 100. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "cm"))
	float MinOpenHeight = 250.f;

	/** After closing the wing in the air it stays closed this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "s"))
	float ReopenSeconds = 0.4f;

	/** A Launch from the ground: the speed forward and up of its running jump, and how long it waits for the height to open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "cm/s"))
	float LaunchForward = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "cm/s"))
	float LaunchUp = 520.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Opening", meta = (ClampMin = "0", Units = "s"))
	float LaunchWaitSeconds = 4.f;

	/** Degrees a second the heading turns at most. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0"))
	float MaxTurnRate = 55.f;

	/** The controller's A and D turn the facing at its key turn rate times this (55 of 190 degrees a second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", ClampMax = "1"))
	float KeyTurnRateShare = 0.29f;

	/** Bank at the full turn rate, and how fast the bank follows the turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", ClampMax = "80"))
	float MaxBank = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0"))
	float BankEase = 3.5f;

	/** Nose down in a full dive and nose up in a full flare: C++ tips the body and the wing by these. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", ClampMax = "80"))
	float DivePitch = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", ClampMax = "80"))
	float FlarePitch = 10.f;

	/** Steering by itself: a point of a path counts as passed inside this distance over the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", Units = "cm"))
	float WaypointRadius = 3000.f;

	/** Steering by itself: the height kept in hand over the last point's ground until the last stretch, the length
	 *  of that stretch (a dive), and how far short of the point the landing's flare should begin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", Units = "cm"))
	float SteerArriveHeight = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", Units = "cm"))
	float SteerDiveRun = 7500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0", Units = "cm"))
	float SteerFlareRun = 3000.f;

	/** A wall, head on: slower over the ground than this share of his speed for WallSeconds closes the wing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Ending", meta = (ClampMin = "0", ClampMax = "1"))
	float WallSpeedShare = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Ending", meta = (ClampMin = "0", Units = "s"))
	float WallSeconds = 0.25f;

	/** How far down the ground is looked for. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Ending", meta = (ClampMin = "0", Units = "cm"))
	float ProbeDepth = 100000.f;

	/** The camera in a glide: the boom's length times this, the pivot this much higher, this field of view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Camera", meta = (ClampMin = "1"))
	float CameraDistanceScale = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Camera", meta = (Units = "cm"))
	float CameraRise = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Camera", meta = (ClampMin = "10", ClampMax = "150"))
	float CameraFieldOfView = 90.f;

	/** Until the animation has its glide clips (the mixer's bGlideLayer): the falling pose is tipped forward by this, to lie under the wing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Stand-in", meta = (ClampMin = "0", ClampMax = "90"))
	float StandInBodyPitch = 70.f;

	/** How fast the body and the wing go into and out of their tilt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Steering", meta = (ClampMin = "0"))
	float AttitudeEase = 6.f;

	/** Log a line of the flight every second (LogBrokenSky). The test command BSGlideLog sets it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glide|Debug")
	bool bLogFlight = false;

private:
	// Character movement runs even with the wing component asleep. Measure the drop from
	// the highest point of the uninterrupted fall, using the server's own steps online.
	UFUNCTION()
	void OnFallModeChanged(ACharacter* Hero, EMovementMode PreviousMode, uint8 PreviousCustomMode);

	UFUNCTION()
	void MeasureFall(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
	double FallTopZ = 0.0;
	bool bFallingUnassisted = false;

	UFUNCTION()
	void OnHeroLanded(const FHitResult& Hit);

	void Finish(EBSGlideEnd Reason);
	void TickFlight(float DeltaTime);
	void TickSteering(float DeltaTime, float& OutPitchInput);
	void TickAttitude(float DeltaTime);
	void TickWing(float DeltaTime);
	void ApplyWingSpread();
	float GetOpenSwitch() const;
	float GetLandFold() const;
	void MeasureGround();
	void MakeGliderMeshes();
	void UpdateGliderMeshes();
	bool HasGlideClips() const;

	/** The hero who owns this glider, as a character and as a hero's body (null if the owner is no hero). */
	ACharacter* GetHero() const;
	IBSHeroPawn* GetHeroBody() const;

	/** The owner's mount and swim, found once (asked every frame). */
	class UBSMountComponent* GetOwnMount() const;
	class UBSSwimComponent* GetOwnSwim() const;
	mutable TWeakObjectPtr<class UBSMountComponent> OwnMount;
	mutable TWeakObjectPtr<class UBSSwimComponent> OwnSwim;

	bool bHasGlider = false;
	bool bCarriedOnly = false;
	bool bGliding = false;

	float Heading = 0.f;
	float ForwardSpeed = 0.f;
	float SinkSpeed = 0.f;
	float Bank = 0.f;
	float DiveShare = 0.f;
	float FlareShare = 0.f;
	float HeightOverGround = 0.f;
	float GlideSeconds = 0.f;
	float TrackLength = 0.f;
	float ReopenLeft = 0.f;
	float LaunchLeft = 0.f;
	/** 0 furled and gone, 1 spread; and after a landing, the seconds until the furl begins. */
	float WingSpread = 0.f;
	float FurlLeft = 0.f;
	bool bStandInWing = false;
	float BlockedSeconds = 0.f;
	/** The frame that made the last step: its length and the speed forward it was given. */
	float StepSeconds = 0.f;
	float StepSpeed = 0.f;
	float LogLeft = 0.f;
	float InputForward = 0.f;
	float InputRight = 0.f;
	float SavedGravityScale = 1.f;
	FVector StartLocation = FVector::ZeroVector;
	FVector LastLocation = FVector::ZeroVector;
	FName StartPlace;
	FBSGlideReport LastReport;

	TArray<FVector> SteerPoints;
	int32 SteerIndex = 0;

	// The body's own place on the capsule, taken when the wing opens and given back when the tilt has eased away.
	FVector RestMeshLocation = FVector::ZeroVector;
	FQuat RestMeshRotation = FQuat::Identity;
	bool bMeshTilted = false;
	float BodyPitch = 0.f;
	float BodyRoll = 0.f;
	float StandInPitch = 0.f;

	/** In the capsule's space at its middle; the open wing hangs on it and is rolled and tipped with the body. */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> WingPivot;

	/** The gear lane's wing; or, as a stand-in, the left half of two flat sheets beside him. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> OpenWing;

	/** Created on the first flight, with the same lifetime as the open sail. */
	UPROPERTY(Transient)
	TObjectPtr<class UBSGlideWind> WingWind;

	/** The stand-in's right half. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> OpenWingRight;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> FoldedWing;
};
