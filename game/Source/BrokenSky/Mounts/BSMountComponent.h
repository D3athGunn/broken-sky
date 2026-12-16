#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSMountTypes.h"
#include "BSRiderFit.h"
#include "BSMountComponent.generated.h"

class ABSHeroCharacter;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** Where the hero is between the ground and the saddle. */
UENUM(BlueprintType)
enum class EBSMountState : uint8
{
	OnFoot,
	GettingOn,
	Mounted,
	GettingOff
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSMountStateChanged, EBSMountState, NewState, FName, MountId);

/** The gallop as the bar under the hero's frame shows it. */
enum class EBSGallopState : uint8
{
	Ready,        // the charge is at least the floor (BSMountSettings.GallopChargeFloor): Shift starts a gallop
	Galloping,    // the speed is on, the charge drains to empty
	Recovering    // the charge is under the floor and fills again; Shift does nothing until the floor is back
};

/**
 * Riding, the classic MMO way: the mount is part of the hero. Getting on adds the mount's mesh under the
 * hero, seats the hero's mesh on the mount's rider socket, and gives the hero the mount's speed, capsule,
 * turn rate and camera. The hero stays one actor, so the player, name plates and AI players need no hand-over.
 */
/** What the player's own call for his mount did (UBSMountComponent::CallFromPlayer). */
enum class EBSMountCall : uint8
{
	GettingOn,
	GettingOff,
	/** He has no mount of his own yet: the quest that gives one is not that far. */
	NotYet,
	/** He may ride, but not now: a fight, a fall, deep water. */
	Refused
};

UCLASS(ClassGroup = (BrokenSky), meta = (BlueprintSpawnableComponent))
class BROKENSKY_API UBSMountComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSMountComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Get on the mount with this id (from the game settings' stable). False if it is unknown or the hero cannot mount now. */
	UFUNCTION(BlueprintCallable, Category = "Mount")
	bool MountById(FName MountId);

	/** Get on the mount described by Spec. */
	bool Mount(const FBSMountSpec& Spec);

	/**
	 * Online, for a hero another machine moves (FBSNet::IsNetDriven: another player's hero on a client, a remote
	 * player's hero on the server): he is on this mount because the network says so (Net/BSNetHeroComponent.h). Nothing
	 * is asked (his own client asked it), and his place is not touched: the step aside and the higher capsule's rise
	 * come with his place from his client. bSeatedAtOnce: in the saddle now, with no getting on (someone who was riding
	 * before this machine saw him). Such a hero gets off with Dismount and DismountAtOnce, as the network says; he
	 * never gets on or off by himself, and his getting off ends only when the network says he is on his feet.
	 */
	bool MountFromNet(FName MountId, bool bSeatedAtOnce);

	/** Online, for a hero another machine moves: he gallops, or does not, as the network says. */
	void SetGallopFromNet(bool bOn);

	/**
	 * The player's own call for his mount: the H key, the bar's button and Oswin's Whistle. On a mount he gets off. On
	 * foot he gets on his own mount (the one chosen at the paddock gate, else the stable's default), if the quests say he
	 * may ride yet (SetPlayerRiding; A Mount of Your Own unlocks it). BSMount, the admin panel and the AI players use
	 * MountById and are never held.
	 */
	EBSMountCall CallFromPlayer();
	/** The quests say whether the player may call a mount, which is his, and the line he reads when he may not. Open until they say otherwise. */
	void SetPlayerRiding(bool bMay, FName InOwnMount, const FString& InNotYetText);
	bool MayPlayerRide() const { return bPlayerMayRide; }
	FName GetOwnMountId() const;
	/** The mount the quests named as his (none: no choice made yet). */
	FName GetChosenOwnMount() const { return OwnMount; }
	const FString& GetNotYetText() const { return NotYetText; }
	/** Whether the mount he is on, or getting on, came by his own call (CallFromPlayer), not by a test command, the admin
	 *  panel or an AI player's brain (MountById). Online the server holds only his own call to his right to ride and to his
	 *  own mount (UBSNetHeroComponent::ServerMount). */
	bool IsByOwnCall() const { return bByOwnCall; }

	/** Get off. */
	UFUNCTION(BlueprintCallable, Category = "Mount")
	void Dismount();

	/** The mount is gone and he is on his feet, now, with no getting-off clip: where there is no ground to stand
	 *  beside it (the water is too deep for the mount: BSSwimComponent). */
	UFUNCTION(BlueprintCallable, Category = "Mount")
	void DismountAtOnce();

	UFUNCTION(BlueprintPure, Category = "Mount")
	EBSMountState GetState() const { return State; }

	/** Where his body goes back to on his own feet, for whoever had moved it on its capsule as the mount took it (a seat
	 *  had raised it onto its top: Quests/BSQuestSeats.cpp). Nothing while he is on foot: his body is not the mount's then. */
	void SetFootPlace(const FVector& MeshLocation);

	/** True from the moment the hero sits until it starts getting off. */
	UFUNCTION(BlueprintPure, Category = "Mount")
	bool IsMounted() const { return State == EBSMountState::Mounted; }

	/** True while the mount is under the hero in any state but on foot. */
	UFUNCTION(BlueprintPure, Category = "Mount")
	bool HasMount() const { return State != EBSMountState::OnFoot; }

	/** 0 on the ground, 1 seated: the share of the way onto the saddle (for the hero's animation). */
	UFUNCTION(BlueprintPure, Category = "Mount")
	float GetSeatAlpha() const { return SeatAlpha; }

	const FBSMountSpec& GetSpec() const { return CurrentSpec; }

	/** Where the last step aside onto a mount began and ended, on the machine that moves him (BeginMount). Online his
	 *  client's request to mount carries the two (Net/BSNetHeroComponent.h). */
	const FVector& GetMountStepFrom() const { return MountStepFrom; }
	const FVector& GetMountStepEnd() const { return MountStepEnd; }

	USkeletalMeshComponent* GetMountMesh() const { return MountMesh; }

	UPROPERTY(BlueprintAssignable, Category = "Mount")
	FBSMountStateChanged OnStateChanged;

	// ---- The rider's fit: feet on the stirrups, hands on the reins, the hip weapon clear of the mount ----
	// The mount's own numbers are data: Content/BrokenSky/Data/mount_fit.json (BSRiderFit.h).

	/** The fit is on. Off, every rider sits as the clips have him (tests compare the two: BSRiderFit 0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit")
	bool bRiderFit = true;

	/** Getting on, feet and hands find their places from this share of the way into the saddle; getting off, they
	 *  have left them by it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit", meta = (ClampMin = "0", ClampMax = "0.99"))
	float FitFromSeat = 0.8f;

	/** A leg or an arm is never straighter than this share of its length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit", meta = (ClampMin = "0.5", ClampMax = "1"))
	float FitMaxReach = 0.985f;

	/** A foot whose tread is further than the leg reaches may point its toe down by up to this, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit", meta = (ClampMin = "0", ClampMax = "60"))
	float FitToeReachDegrees = 30.f;

	/** The rider's mesh is drawn while this many times its own bounds are in sight. On a mount his legs hang below
	 *  his root, outside the bounds of a body that stands: without this a camera that sees only his boot and the stirrup
	 *  loses him, and getting on from the ground too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit", meta = (ClampMin = "1", ClampMax = "6"))
	float MountedBoundsScale = 3.f;

	/** The hero's sockets a stowed weapon hangs from at the hip (the gear's names); a piece on one of them is turned
	 *  clear of the mount while he rides. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit")
	TArray<FName> HipSockets = { TEXT("Gear_HipL"), TEXT("Gear_HipR") };

	/** Draws the fit's places (tread, foot, rein end) as small crosses, for a test's pictures. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Fit")
	bool bShowFitMarks = false;

	const FBSRiderFitPose& GetRiderFitPose() const { return RiderFitPose; }

	/** For tests: the left foot's place and the knee's push on the mount he rides now, in place of the data's
	 *  (BSRiderFitTry); bOn false takes the data's again. It holds until he gets off. */
	void TryFootPlace(bool bOn, const FVector& FootLeft, float KneeOut);

	/** The fit measured on the bodies as they are shown now, one line a thing, each ending in yes or NO: sole to
	 *  tread, fist to rein end, blade to the mount's body. For tests (BSRiderFitCheck). */
	void DescribeFit(const FString& Label, TArray<FString>& OutLines) const;

	/** A place of the rider in the world, for a test's camera: foot, hand, hip (his left side) or anything else for
	 *  his middle. */
	FVector GetFitPlace(FName Part) const;

	// ---- The gallop: Shift held while the player's hero rides forward (BSMountSettings.h has the rules) ----
	// Not in water he wades or swims in, not in a fight (mounting is barred there too), not while getting on or off;
	// a jump at a gallop goes on galloping, a gallop is not begun in the air. A glide never comes to a rider.

	/** True while the gallop's speed is on. */
	bool IsGalloping() const { return bGalloping && State == EBSMountState::Mounted; }

	/** Online, on the rider's own client: the server did not take his gallop, or its count of the charge ran out. He
	 *  rides on at a run, with the server's charge. bSpent, the server's own word: a spent charge ends it as a spent
	 *  charge does here (Shift still held begins the next one by itself at the floor); a refusal wants a fresh press,
	 *  also when the gallop here had already ended before the refusal came. */
	void EndGallopFromServer(float ServerCharge, bool bSpent);

	/** The charge: 1 full, 0 spent. */
	float GetGallopCharge() const { return GallopCharge; }

	/** The developers' panel's endless stamina (devpanel-001, 9 Dec 2026): while it is on, a gallop spends nothing
	 *  and the charge is kept full. Off by default; the panel switches it on its hero's own component only. In online
	 *  play the server keeps its own count (BSNetHeroComponent): his client tells it of this flag, and the flag acts on
	 *  the client only once the server has said it keeps its count full too (SetGallopEndlessFromServer). */
	void SetGallopEndless(bool bOn);
	bool IsGallopEndless() const { return bGallopEndless; }
	/** Whether this machine decides the charge: not an online client, whose gallop the server's own count ends. The
	 *  endless flag acts where this is true, or where the server has said it keeps its own count full. */
	bool DecidesGallopCharge() const;
	/** An online client: the server's answer to the flag's last change (lane online, 9 Dec 2026), whether it keeps its
	 *  own count of this hero's charge full, and that count. Kept full, the flag acts here too; not kept, the bar takes
	 *  the server's count (a refill it made, or a refusal). A later change of the flag forgets it. */
	void SetGallopEndlessFromServer(bool bOn, float ServerCharge);
	/** How many times the flag has changed (each SetGallopEndless that changes it): what the server's answer names. */
	uint8 GetGallopEndlessChanges() const { return GallopEndlessChanges; }

	EBSGallopState GetGallopState() const;

	/** The least charge a gallop begins with (BSMountSettings.GallopChargeFloor), 0 to 1: the bar marks it. */
	static float GetGallopChargeFloor();

	/** What the mount's top speed is multiplied by now: the settings' GallopSpeedScale while galloping, else 1. */
	float GetGallopSpeedScale() const;

	/** Seconds the last gallop that ended lasted (0 before the first); the gallop under way's own seconds so far. */
	float GetLastGallopSeconds() const { return LastGallopSeconds; }
	float GetGallopSecondsSoFar() const;

	/** For a test: measure the ground speed and the mount's stride over the next Seconds; the result is logged then
	 *  (BSGallopMeasure) and kept for GetMeasured. */
	void BeginGallopMeasure(float Seconds, const FString& Label);

	/** The last measure: centimetres a second over the ground, and the gallop clip's play rate (its own seconds a
	 *  second: 1 at the speed the clip was made for). */
	void GetMeasured(float& OutSpeed, float& OutPlayRate) const { OutSpeed = MeasuredSpeed; OutPlayRate = MeasuredPlayRate; }

	/** One line: the gallop's state, charge, speed and why it last ended. */
	FString DescribeGallop() const;

	/** Each gallop's start and end goes to LogBrokenSky with its reason (tests: BSGallopLog 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Gallop")
	bool bLogGallop = false;

private:
	bool bPlayerMayRide = true;
	FName OwnMount;
	FString NotYetText;
	/** True while CallFromPlayer calls MountById; IsByOwnCall is set from it as a mount begins. */
	bool bCallingOwn = false;
	bool bByOwnCall = false;

	/** Tells the hero (IBSHeroPawn::OnMountChanged) of the state as it is now: called after SetState, when he gets on
	 *  (BeginMount) and when he is back on his feet (after RestoreBodyOnFoot and SetState(OnFoot)). */
	void TellHero();

	void UpdateGallop();
	/** bFreshPress: with Shift still down, the next gallop wants it let go and pressed again. */
	void EndGallop(const TCHAR* Why, bool bFreshPress = true);
	void UpdateGallopMeasure(float DeltaTime);

	float GallopCharge = 1.f;
	bool bGalloping = false;
	/** SetGallopEndless: the charge neither drains nor falls under full. */
	bool bGallopEndless = false;
	/** SetGallopEndlessFromServer: on an online client, the server keeps its count full too. */
	bool bGallopEndlessFromServer = false;
	uint8 GallopEndlessChanges = 0;
	/** A gallop ended while Shift was still down, by anything but a spent charge: the next one wants a fresh press. */
	bool bGallopWantsRelease = false;
	/** World seconds of the gallop's last update; the charge fills on by the time between, also across a time on foot. */
	double GallopClock = -1.0;
	double GallopBegan = 0.0;
	float LastGallopSeconds = 0.f;
	FString LastGallopEnd;

	// A test's measure (BeginGallopMeasure).
	float MeasureLeft = 0.f;
	float MeasureSeconds = 0.f;
	float MeasureDistance = 0.f;
	float MeasureStrides = 0.f;
	float MeasureLastPhase = -1.f;
	FVector MeasureLastPlace = FVector::ZeroVector;
	FString MeasureLabel;
	float MeasuredSpeed = 0.f;
	float MeasuredPlayRate = 0.f;

private:
	/** The mount comes under him: what Mount does after its checks, and all of MountFromNet. */
	bool BeginMount(const FBSMountSpec& Spec, bool bSeatedAtOnce);
	void SetState(EBSMountState NewState);
	void ApplyMountedBody();
	void RestoreBodyOnFoot();
	void UpdateRiderFit();
	void MeasureRider();
	void PlaceHipPieces(float Seated);
	FVector SeatToHero(const FVector& InSeat) const;
	FVector HeroToSeat(const FVector& InHero) const;
	bool ReinEndInWorld(int32 Side, FVector& OutPlace) const;
	void PlaceReins();
	float BladeToMount(const UStaticMeshComponent* Piece, float& OutShare) const;
	float LineToMount(const FVector& From, const FVector& To, float& OutShare) const;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> MountMesh;

	/** The mount mesh's pose and draw settings by whose mount it is (the player's, or anyone else's). */
	void ApplyMeshCost();
	bool bMeshCostForPlayer = false;
	bool bMeshPosedAlways = false;   // (the mount this machine's own player rides)

	FBSMountSpec CurrentSpec;
	/** The short way, over the ground, out of what is solid round him that the mount's wider body would stand in (the
	 *  level and what moves in it; other heroes and creatures are left out). Zero where the mount has room, and in a gap
	 *  too narrow for it. Asked on his feet, before the mount's capsule is his. */
	FVector WayToRoom(const FBSMountSpec& Spec) const;
	FVector MountStepFrom = FVector::ZeroVector;
	FVector MountStepEnd = FVector::ZeroVector;

	// The fit: the mount's entry, this frame's order for the hero's animation, the rider's own measures.
	const FBSMountFit* MountFit = nullptr;
	FBSMountFit TriedFit;
	FBSRiderFitPose RiderFitPose;
	TWeakObjectPtr<const UObject> MeasuredBody;
	FVector SoleInToe[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector GripInHand[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector ReinInBone[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bReinMeasured = false;
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FQuat> HipTurns;
	float FitSeated = 0.f;
	float FootBoundsScale = 1.f;
	FDelegateHandle BonesHandle;

	// The piece of rein from the mesh's rein end to each fist: a plain box, stretched between the two each frame.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ReinStraps[2];

	UPROPERTY()
	TObjectPtr<UStaticMesh> StrapMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StrapMaterial;
	EBSMountState State = EBSMountState::OnFoot;
	float StateSeconds = 0.f;
	float SeatAlpha = 0.f;

	// What the hero was on foot, to put back.
	float FootCapsuleRadius = 38.f;
	float FootCapsuleHalfHeight = 92.f;
	FVector FootMeshLocation = FVector::ZeroVector;
	FRotator FootMeshRotation = FRotator::ZeroRotator;
	FVector FootMeshScale = FVector::OneVector;

	/** The owner's swim component, found once (the gallop asks every frame). */
	TWeakObjectPtr<const class UBSSwimComponent> OwnSwim;
};
