#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/CharacterMovementReplication.h"
#include "BSHeroMovementComponent.generated.h"

class UBSNetHeroComponent;

/** A hero's move as it goes from his client to the server: the engine's, and the yaw of his body after it. */
struct FBSHeroNetworkMoveData : public FCharacterNetworkMoveData
{
	/** The body's yaw when the move was done, as the engine packs an angle into 16 bits. */
	uint16 BodyYaw = 0;

	virtual void ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove, ENetworkMoveType MoveType) override;
	virtual bool Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap, ENetworkMoveType MoveType) override;
};

struct FBSHeroNetworkMoveDataContainer : public FCharacterNetworkMoveDataContainer
{
	FBSHeroNetworkMoveDataContainer()
	{
		NewMoveData = &HeroMoves[0];
		PendingMoveData = &HeroMoves[1];
		OldMoveData = &HeroMoves[2];
	}

	FBSHeroNetworkMoveData HeroMoves[3];
};

/** Why the server refused a place a client reported for its hero. */
enum class EBSMoveRefusal : uint8
{
	None,
	/** A way of moving the game has not (anything but walking, falling and the swim's flight). */
	Mode,
	/** Further than his state's top speed allows in the time the server's own clock gave him. */
	Speed,
	/** Something stands between where he was and where he says he is. */
	Wall,
	/** Walking where there is no ground he can stand on, or up and down faster than a slope and a step allow. */
	NoGround,
	/** Higher in the air than a jump from where he left the ground can be, or not coming down under the wing. */
	Air,
	/** Afloat where there is no water, over it, or where it is too shallow to swim. */
	NoWater,
	/** Further from where the server's own run of his moves ended than lost moves explain (on foot, on a mount, in a fall). */
	Apart,
	Count
};

/**
 * A hero's movement in the online game (stage 1; the wiki page tech-online, steps 5 and 6).
 *
 * In single player it is the engine's character movement and nothing else: none of what follows runs.
 *
 * Online the hero's own client moves him, as in single player, and the engine sends every move to the server with its
 * time stamp. Three things are added here.
 *
 * 1. On the server, the check of every reported place (ServerCheckClientError), inside the engine's own path and
 *    before a place or a way of moving is accepted:
 *      - on foot, on a mount and in a fall the server has run the same move itself, swept through the level with its
 *        steps and slides; the client's place must be near where that ended (what lost moves explain) and the last
 *        short sweep to it must be free. In the glide and the swim, which only the client runs (MoveAutonomous leaves
 *        them out), the sweep is from the last accepted place;
 *      - the way gone over the ground is charged against a budget that fills with the server's own clock at the top
 *        speed of the state the server holds, so a client clock that runs fast gains nothing and a burst after lost
 *        packets stays legal;
 *      - walking needs a floor by the engine's own rule and rises no faster than a slope and a step, the air has a
 *        jump's own ceiling from the last place taken, a wing comes down, a swimmer is in water deep enough to swim.
 *    The first move is judged like every other, from where the server put the hero. A wing and a gallop are also
 *    read from the move itself (two of the engine's spare flags, FBSHeroSavedMove): the request that tells the
 *    server of them travels apart from the moves and may come later, and the move is believed where the server
 *    would take the request.
 *    A refused move is answered by the engine's own time-stamped correction: the client is set back and replays what
 *    it has done since. It is logged (BSNetGuard) and nobody is punished.
 * 2. The body's yaw travels with the move, and the server turns the hero by it: the hero's own Tick, which turns him
 *    to his facing in single player, does not run for a hero moved from another machine.
 * 3. On a client, another player's hero is eased to the place the server sends as a whole: the capsule itself is
 *    brought there, not the mesh under it as the engine does. The mount, the wing, the float and the ground fit all
 *    place the mesh themselves, and the engine's own smoothing would write over them every frame. The engine is
 *    told that its own smoothing is always done (bNetworkSmoothingComplete): while it is not, the engine holds the
 *    mesh still in the world through every predicted step and counts on its own smoothing to put it back, and a
 *    body left to that trails metres behind its capsule (seen on 2 Dec 2026: a horse galloping with an empty saddle).
 */
UCLASS()
class BROKENSKY_API UBSHeroMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UBSHeroMovementComponent();

	/** On a dedicated server: what hangs on him only to be looked at (the camera and its arm, the stand-in shapes, the empty
	 *  pieces of gear) is taken off his body, for each of his steps would carry it along (DropUnseenParts; piece NN). */
	virtual void BeginPlay() override;

	// ---- the server's side of a hero another machine's player moves (and on his own client, each saved move played
	// again after a correction, counted once played while that replay is counted: ClientUpdatePositionAfterServerUpdate)
	virtual void ServerMove_HandleMoveData(const FCharacterNetworkMoveDataContainer& MoveDataContainer) override;
	virtual void MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel) override;
	/** The hero's own client: his keys do not move him while the show of a dash the server runs does (SetMovesStandAlone). */
	virtual FVector ConsumeInputVector() override;
	/** The hero's own client: no jump begins while the show of a dash moves him (the server would not run it). */
	virtual bool CanAttemptJump() const override;
	virtual bool ServerCheckClientError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation,
		FMovementBaseInterfaceData* ClientMovementBaseInterfaceData, FName ClientBaseBoneName, uint8 ClientMovementMode) override;
	using Super::ServerShouldUseAuthoritativePosition;
	/** A dead hero's place is the server's: no move of his client sets it, not even by the width of a check's margin. */
	virtual bool ServerShouldUseAuthoritativePosition(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation,
		FMovementBaseInterfaceData* ClientMovementBaseInterfaceData, FName ClientBaseBoneName, uint8 ClientMovementMode) override;
	virtual bool ForcePositionUpdate(float DeltaTime) override;
	/** Tests (BSNetMoves stop): this machine's client makes and sends no moves, as one whose movement packets stopped
	 *  (its requests still go). The server's own clock must then end what it waits for. */
	static bool bTestSendsNoMoves;
	/** Tests (BSNetMoves join): above 0, this machine's client waits so long (s) between the moves it sends, whatever
	 *  its frame rate, so it joins the moves between: a window that draws slowly joins none otherwise. */
	static float TestJoinSeconds;
	virtual float GetClientNetSendDeltaTime(const APlayerController* PC, const FNetworkPredictionData_Client_Character* ClientData, const FSavedMovePtr& NewMove) const override;
	virtual void ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration) override;
	/** Tests (BSNetMoves late): while the show of a dash runs here, this machine's client makes its moves and keeps
	 *  them back; TestKeptMovesWait seconds after the show's end it sends them, and makes no new move until then: moves
	 *  from before the dash's end that reach the server after its word that the dash was shown. */
	static bool bTestKeepsShowMoves;
	static float TestKeptMovesWait;
	/** Tests (BSNetCheat stay): this machine's client takes no place the server sends (a correction is acknowledged as a
	 *  good move and not applied), as a client that has not taken the server's place yet: it goes on reporting the old
	 *  one. PlacesNotTaken counts the corrections it let go by. */
	static bool bTestTakesNoPlace;
	int32 PlacesNotTaken = 0;
	/** Tests (BSNetCheat afloat): this machine's client reports its hero's moves as a swimmer's wherever he stands
	 *  (it holds his way of moving at the swim's, with no speed): a report at the right place that a later rule of
	 *  the server's check refuses (no water there). */
	static bool bTestReportsAfloat;
	/** Tests (BSNetCheat wing): this machine's client reports every move of its hero as made under an open wing, and
	 *  stands still a tenth of a second in each frame, so its moves are as long as a move may be: a move the server
	 *  leaves to his client, with a fall's allowance, from wherever he stands. */
	static bool bTestReportsWing;
	/** Tests, the server's copy of a remote hero (BSNetJoinChecks <ms>): his moves pass unchecked, the server's own run
	 *  of them standing, until their seconds add up to so many milliseconds, and the move that reaches it is checked
	 *  with all of them (one long MoveSeconds), as when the engine lets moves pass between two checks (its update delay
	 *  after a correction: ServerMoveHandleClientError returns before any check, and keeps the server's own run). 0:
	 *  each move is checked, as the engine does it otherwise. */
	int32 TestChecksJoinedMs = 0;
	/** Tests (BSNetRun mark, BSNetRun check): on his own client, from the mark on, for how long his keys moved him
	 *  (KeysSeconds: not while the show of a dash did) and how far that could take him at most, at his top speed of
	 *  each of those frames (KeysWayMost), and where he stood at the mark. */
	void MeasureKeys();
	double GetKeysSeconds() const { return KeysSeconds; }
	double GetKeysWayMost() const { return KeysWayMost; }
	const FVector& GetKeysFrom() const { return KeysFrom; }
	bool AreKeysMeasured() const { return bKeysMeasured; }
	virtual void ClientHandleMoveResponse(const FCharacterMoveResponseDataContainer& MoveResponse) override;
	/** His own client: the saved moves played again after a correction; the first correction taken after a dash's end
	 *  counts them, by whether each was made after that end. */
	virtual bool ClientUpdatePositionAfterServerUpdate() override;
	/** Tests (BSNetMoves wrap): his client's move stamp goes forward to so many seconds before it begins anew, in steps
	 *  the server takes (under half the length of the count). Says where the stamp is then, or an empty line if this
	 *  machine moves no hero. */
	FString TestWrapStamp(float SecondsBefore);
	/** His own client: the stamp its next move will carry or the last one carried (-1: this machine does not move him). */
	float GetClientStampNow() const;
	/** The server: the stamp of the newest move it has from his client (-1: none here). */
	float GetNewestClientStamp() const;
	/** The server: his client's move stamps have begun anew. The stamps kept here for a dash go back with the count. */
	virtual void OnClientTimeStampResetDetected() override;
	virtual void CallServerMovePacked(const FSavedMove_Character* NewMove, const FSavedMove_Character* PendingMove, const FSavedMove_Character* OldMove) override;

	// ---- low fences (Movement/BSLowFences.h): a hero in the air near a fence's top passes it
	virtual void PhysFalling(float deltaTime, int32 Iterations) override;
	virtual void ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
	/** Another player's hero whom the server's last word has standing (SimulatedTick, ShouldHoldStanding): he has the
	 *  floor he stands on there, whatever this machine finds under him. Everyone else: the engine's own look. */
	virtual void FindFloor(const FVector& CapsuleLocation, FFindFloorResult& OutFloorResult, bool bCanUseCachedLocation, const FHitResult* DownwardSweepResult = nullptr) const override;
	/** The move check: can he stand at that place, by the engine's own floor rule? Another hero's body there hides no ground
	 *  (OutPast: it did, and the second look found some). */
	bool HasGroundAt(const FVector& At, bool* OutPast = nullptr);
	/** The engine's own collision; without other heroes' bodies while the move check looks for ground past them (HasGroundAt). */
	virtual void InitCollisionParams(FCollisionQueryParams& OutParams, FCollisionResponseParams& OutResponseParam) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---- the hero's own client: its moves carry his wing and his gallop
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	/** On the hero's own client: is his wing open, does he gallop, as this move is made. */
	bool OwnerGlides() const;
	bool OwnerGallops() const;

	// ---- another player's hero on a client
	virtual void SmoothCorrection(const FVector& OldLocation, const FQuat& OldRotation, const FVector& NewLocation, const FQuat& NewRotation) override;
	virtual void SmoothClientPosition(float DeltaSeconds) override;
	virtual void SimulatedTick(float DeltaSeconds) override;

	/** Another player's hero is set where the server has him, now: when his body changes shape (getting on a mount). */
	void SnapProxy();

	/**
	 * The server moved the hero itself (a test's teleport): he is set there, the check begins anew from that place,
	 * and his client is told at once by the engine's correction.
	 */
	void ServerPlace(const FVector& Location, float Yaw);

	/** A hero who falls was put somewhere else in the air: whoever measures his fall begins anew from there. */
	void TellNewFall();

	/**
	 * The engine's launch taking effect (ACharacter::LaunchCharacter, had in the next run of his movement). On the
	 * server's copy of a remote player's hero it is a throw the server gives him (a blow's knockback, a test's throw):
	 * his client knows of it only from the server's correction, so it is taken as a placing that moves (NoteServerThrow),
	 * from the move that has it; one had while the server runs him itself (a dash) is given up. Elsewhere the engine's
	 * own.
	 */
	virtual bool HandlePendingLaunch() override;
	virtual void Launch(FVector const& LaunchVel) override;

	/**
	 * The server runs the hero itself for a while: a dash, a charge or a leap of his (UBSCombatComponent::StartDash
	 * moves his body by the rule's own steps). From BeginServerRun his client's moves are not run and do not turn him,
	 * and the places it reports are neither taken nor set right: his client shows the same dash
	 * (UBSCombatComponent::ShowDash), a moment behind, and his keys do not move him while it does. ServerRunOver: the
	 * dash has ended; the hold goes on until his client says it has shown it to its end and stands where the server
	 * has him (EndServerRun; the request combat.dash_shown), or UBSNetSettings::DashCatchUpSeconds after the end, when
	 * the server's place is sent to him as after any other placing. The check then goes on from the server's place,
	 * with the way he may have gone since the dash ended here (never more than DashCatchUpSeconds of it).
	 *
	 * The hold ends by the server's own clock too (TickComponent), whether a move of his arrives or not: a client that
	 * sends nothing does not keep it open, and a word that comes after it is a word for no dash.
	 *
	 * ClientStamp: the stamp of the last move his client made before it stood at the dash's end (CloseMovesAtDashEnd;
	 * his word carries it). A move with that stamp or an earlier one was made while the show still ran: such a move is
	 * heard and no more, as during the hold, until a newer move has come (the engine takes none older after that) or
	 * his client's stamps have begun anew.
	 *
	 * TakeDashShown is his client's word: it judges the server's clock first (a word after the wait is for no dash),
	 * then the stamp. A stamp that is missing, not a number, behind the newest move the server had from him when the
	 * dash began, or further ahead of the newest it has now than DashStampAheadMost, is not believed: the hold ends as
	 * the clock ends it, with the server's place sent to him (BadStamp).
	 */
	/** WaySeconds: the dash's own time from here at its speed (0 for one that is there at once). */
	void BeginServerRun(double WaySeconds);
	void ServerRunOver();
	/** The server: when (its world clock) it stops waiting for his client's word of the dash it runs now. Never before
	 *  the time the beginning's word promised (the way's own time and DashCatchUpSeconds after the beginning), also when
	 *  the dash ends early here (a wall his client may not have): the show his client runs ends by that time, so his
	 *  keys are never held while the server no longer waits. Later, if the dash ends later: DashCatchUpSeconds after its
	 *  end. Never later than DashMostSeconds after the beginning. */
	double GetServerRunDeadline() const;
	bool IsServerRun() const { return bServerRun; }
	enum class EDashWord : uint8 { NoHold, Taken, BadStamp };
	EDashWord TakeDashShown(float ClientStamp);
	/**
	 * The hero's own client, as it puts him at the place a dash ended: the move it has made and not yet sent goes to
	 * the server now (the engine keeps one back to join it to the next), and the moves it keeps to play again after a
	 * correction are let go: all of them were made while the show moved him, none is played from the new place, and a
	 * correction that names one of them is not applied. Gives the stamp of the last move made: every move made after
	 * this has a later one.
	 */
	float CloseMovesAtDashEnd();

	/**
	 * The hero's own client: while the show of a dash the server runs moves his body between his moves, his keys do
	 * not move him (ConsumeInputVector: the server runs none of his moves then), and each move is sent as it is. The
	 * engine joins a move to the one before it when it can, and to do so it sets the body back to where the earlier one
	 * began: that took back most of a dash's steps (the leap went 84 cm of 800, 4 Dec 2026). Off again: the next two
	 * moves still stand alone (the one that begins where the show left him).
	 */
	void SetMovesStandAlone(bool bOn);
	/** For the move being made now (FBSHeroSavedMove::SetMoveFor): whether it stands alone. Counts the moves after the end. */
	bool TakeMoveStandsAlone();
	/** His own client: his keys do not move him now (SetMovesStandAlone is on). */
	bool AreMovesStandAlone() const { return bMovesStandAlone; }
	/** His own client: how many of the server's corrections the engine has taken (ClientHandleMoveResponse). */
	int32 GetCorrectionsTaken() const { return CorrectionsTaken; }
	/** A test's measure of a fall his own client runs (heard.high_fall), as a saved move found it when it began. The
	 *  engine joins a move to the one before it by setting him back to where the earlier one began and running both
	 *  again (FBSHeroSavedMove::CombineWith): the measure goes back with him, so the earlier move's steps are not added
	 *  twice (the judge's read online-next-10dec-7). A move played again after a correction takes its mark anew where
	 *  its replay begins (FBSHeroSavedMove::PrepMoveFor; read -8). Fall: which fall and run of steps it belongs to. */
	struct FOwnFallMark
	{
		int32 Fall = 0;
		double Rise = 0.0;
		float Way = 0.f;
	};
	FOwnFallMark MarkOwnFall() const { return FOwnFallMark{OwnFallSerial, OwnFallRise, OwnFallWay}; }
	void RewindOwnFall(const FOwnFallMark& Mark);
	int32 GetServerRunsTimedOut() const { return ServerRunsTimedOut; }

	/** The server's: the hero's state changed (a wing opened or closed, he got on or off): a fall keeps the speed over the ground his state gave him. */
	void NoteStateChanged();
	/** The server's, as it takes his request to mount, while his capsule is still the one on foot: the step aside his own
	 *  client made (from StepFrom to StepEnd there, at most Most) is made here too, swept from the server's own place.
	 *  Not if his moves have brought it already (the server has him nearer its end than its beginning), not from a
	 *  place that is not the last one taken, and not past what his way's reserve holds: the next report is charged
	 *  for it like any way, so mounting over and over gives a cheat no way for nothing. Whether the step was made. */
	bool ServerTakeMountStep(const FVector& StepFrom, const FVector& StepEnd, float Most);
	/** Seconds since his way of moving last changed on this machine (a snapshot's mode_ms). */
	double GetModeSeconds() const;

	/** How many reported places the server took and refused for this hero, and the refusals by their reason. */
	int32 GetAccepted() const { return Accepted; }
	int32 GetRefused() const { return RefusedAll; }
	int32 GetRefused(EBSMoveRefusal Why) const { return Refused[static_cast<int32>(Why)]; }
	static const TCHAR* RefusalWord(EBSMoveRefusal Why);

	/** One line for a test: accepted, refused, each reason's count, and how near honest play came to the limits:
	 *  the least of the way's budget left after a move taken, as a percentage of the full budget of that moment
	 *  (credit_least; -1: it was never full), and the most a place taken was from the server's own run, in cm
	 *  (apart_most). Both since the hero was last placed by the server. */
	FString DescribeChecks() const;

private:
	FBSHeroNetworkMoveDataContainer HeroMoveDataContainer;

	UBSNetHeroComponent* GetNetHero() const;
	mutable TWeakObjectPtr<UBSNetHeroComponent> NetHero;

	/** The server holds him in a way of moving that only his client runs: the glide, the swim. */
	bool IsClientRun() const;
	void ResetMargins();
	/** The check goes on from where the server itself has him: place, way of moving, air history, speed allowance. */
	void AdoptServerPlace(const FVector& Place);
	bool Refuse(EBSMoveRefusal Why, const FVector& Reported, const FVector& ServerEnd, float Way, const TCHAR* Detail);
	bool IsWayBlocked(const FVector& From, const FVector& To, bool bInAir) const;

	/** In the air: a low fence on his way whose top his feet are near stops him no longer (he vaults it). */
	void VaultLowFences();
	/** On the ground again and clear of a fence he vaulted: it stops him again. */
	void EndVaults();
	/** The fences that do not stop him now. */
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Vaulted;
	/** The highest he may be now by the air's record (the jump's curve, or the wing's line); no record: no limit. */
	double AirLine(double Now, bool bWithSlack) const;
	/** A move refused as air: the server has him no higher than the air's line by its own clock, with no slack (a sweep
	 *  down from where its run of his moves ended, stopped by what is under him). Returns where he is now. */
	FVector PullDownToAirLine(double Now);

	// The server's record of a remote hero.
	bool bHasAccepted = false;
	FVector AcceptedLocation = FVector::ZeroVector;
	EMovementMode AcceptedMode = MOVE_Walking;
	double LastCheckTime = 0.0;
	float PendingMoveSeconds = 0.f;
	/** Centimetres over the ground he may still go: it fills by the server's clock at his state's top speed. */
	float WayCredit = 0.f;
	/** Seconds of his moves the server may still run itself: it fills by the server's clock. */
	float RunCredit = 0.f;
	double RunClock = 0.0;
	bool bRunClock = false;
	/** How many steps aside onto a mount the server made for him (ServerTakeMountStep). */
	int32 MountStepsTaken = 0;
	double ModeSince = 0.0;
	/** In the air: where and when he left the ground (or the wing closed), with what speed up at most, and the speed over the ground he may keep. */
	bool bAirRecord = false;
	double AirSince = 0.0;
	float AirFromZ = 0.f;
	float AirUpSpeed = 0.f;
	float AirCarrySpeed = 0.f;
	/** Under the wing: where and when it opened. */
	bool bGlideRecord = false;
	double GlideSince = 0.0;
	float GlideFromZ = 0.f;
	/** The wing's first half second without sink is given once in one time in the air: reset, as AirLostUsed is, only
	 *  where he is known to be out of the air (a dash that ends in the air gives it no second time). */
	bool bGlideGraceUsed = false;
	/** Seconds of his client's lost time in the air the record was moved on by (AirLostCredit): in this time in the air,
	 *  and in all (the guard's air_lost_ms). AirLostUsed is reset only where he is known to be off the air: taken on the
	 *  ground or afloat, put there by the server's own run, placed by the server, or at a dash's end when he is not
	 *  falling. A record that begins anew in the air (after a dash the server ran) keeps what this time in the air used. */
	float AirLostUsed = 0.f;
	float AirLostTotal = 0.f;
	/** How far his client is behind in this record: the server's time of his moves since the anchor (AirServerAt) less
	 *  the seconds his client ran of them (AirClientSeconds), of which AirAnchorCredited is given already.
	 *  PendingClientSeconds: those of the moves since the last check. AirBehindMost: the most it ever was (the guard's
	 *  air_behind_ms_most). */
	double AirServerAt = 0.0;
	double AirClientSeconds = 0.0;
	float PendingClientSeconds = 0.f;
	float AirAnchorCredited = 0.f;
	float AirBehindMost = 0.f;
	/** The most a move refused as air (not in a quiet moment) was over the air's line, in cm: the guard's
	 *  air_refused_over_cm_most, so that a test can tell its own cheat's refusal from any other. */
	float AirRefusedOverMost = 0.f;
	/** How often a move refused as air pulled him down to the line (air_pulled), and the most it took him down in one, in
	 *  cm (air_pulled_cm_most). */
	int32 AirPulled = 0;
	float AirPulledMost = 0.f;
	float LastCeiling = 0.f;
	/** The move being run says his wing is open (and the server would take the request), or the server holds it open. */
	bool bMoveGlides = false;
	/** Every move since the last check was one only his client runs (decided before each move, not after it). */
	bool bMovesClientRun = false;
	/** The ceiling of the last place taken: what a fall may keep (a refused report gives none). */
	float TakenCeiling = 0.f;
	/** Seconds the air's curve is read late for moves that came in a bunch after a gap. */
	float LateCredit = 0.f;
	/** When his client's last move came, and when a place of his was last taken (the server's clock). */
	double LastMoveSeen = 0.0;
	double LastTaken = 0.0;
	/** The time stamp of the last move checked (his client's clock): what lies between two stamps and was not in the
	 *  moves that came is the time of moves that were lost. */
	float LastStamp = -1.f;
	/** Centimetres he may still come down through the air or the water: it fills by the server's clock. */
	float DropCredit = 0.f;
	/** Refused moves that were set right without a count (QuietUntil). */
	int32 RefusedQuiet = 0;
	/** How near honest play came to the limits (DescribeChecks). The budget's least is counted from the moment it
	 *  was first full (after the server places a hero it begins nearly empty, by design). */
	float LeastCredit = 0.f;
	float MostApart = 0.f;
	bool bCreditWasFull = false;
	/** Until then a refused move is set right without a count or a line (the server has just moved him itself). */
	double QuietUntil = 0.0;
	/** The server set his place itself (ServerPlace, or a hold the clock ended): until a report of his is at that place
	 *  (PlaceTakenRadius), none is taken. Tests' counts: such reports refused, in all. */
	bool bAwaitsPlace = false;
	/** The newest move's stamp the server had from him when it set his place, and how often his stamps had begun anew
	 *  by then: a move stamped within PlaceStampSlack of it was made before his client could have heard of the place. */
	float StampAtPlace = -1.f;
	int32 StampResetsAtPlace = 0;
	/** The stamp of the move being checked now (ServerCheckClientError), for Refuse. */
	float CheckingStamp = -1.f;
	/** Refused moves from before a placing that came after the quiet moment, set right without a count (a test's count). */
	int32 RefusedBeforePlace = 0;
	void NotePlaceStamp();
	/** A move refused as air pulled him down (PullDownToAirLine): until a move of his is taken, a refused one his client
	 *  made after it and within PlaceStampSlack of its stamp, before it could have heard of the pull, is set right without
	 *  a count, as after a placing (pull_quiet; lane online, 10 Dec 2026). */
	bool bAwaitsPull = false;
	float StampAtPull = -1.f;
	int32 StampResetsAtPull = 0;
	int32 RefusedBeforePull = 0;
	/** The server threw him (Launch): none of his reports is taken until one is at the server's own run of his moves,
	 *  which has the throw, as after a placing; the moves on their way are set right without a count, the correction
	 *  goes out at once, and the fall that follows may keep the throw's speed over the ground and begin with its speed
	 *  up (ThrowUpSpeed). Tests' counts: thrown, thrown_in_run (a throw had while the server runs him itself, a dash:
	 *  given up). Lane online, 10 Dec 2026. */
	void NoteServerThrow(const FVector& LaunchVel, bool bWasInAir);
	/** The wait for his client is a throw's: a report is at the server's run only in the server's own way of moving there
	 *  (a client that stood still is not on its way however near; the judge's read online-next-10dec-4). */
	bool bAwaitsThrow = false;
	float ThrowUpSpeed = 0.f;
	/** His own client of a joined game, in a game started for tests: a fall it runs itself is measured by its own steps
	 *  (PhysFalling): where it began, its fastest step over the ground, its way over the ground, and its steps up and
	 *  down added since it began or since the last correction he took (which moves him by no step), with the most they
	 *  came to. */
	bool IsOwnFallMeasured() const;
	/** Has the step of the fall opened in PhysFalling: from where it began to where he is now, over Seconds. */
	void NoteOwnFallStep(float Seconds);
	FVector OwnFallFrom = FVector::ZeroVector;
	float OwnFallFastest = 0.f;
	float OwnFallWay = 0.f;
	double OwnFallRise = 0.0;
	double OwnFallRiseMost = 0.0;
	/** Begun anew with each fall and each correction taken: a saved move's mark of an earlier one is not put back. */
	int32 OwnFallSerial = 0;
	/** Of this fall: the saved moves played again after a correction while he fell, and the joins that put rise back. */
	int32 OwnFallReplayed = 0;
	int32 OwnFallPutBack = 0;
	bool bOwnFallStepOpen = false;
	FVector OwnFallStepFrom = FVector::ZeroVector;
	float OwnFallStepSeconds = 0.f;
	int32 Thrown = 0;
	int32 ThrownInRun = 0;
	/** Of the throws: those he had while in the air (thrown_in_air). */
	int32 ThrownInAir = 0;
	/** Of the throws: those asked for while the server ran him itself, had with his first move after it
	 *  (thrown_after_run); whether the launch waiting now was asked for during such a run; and whether one such waits
	 *  for his first move after the run. */
	int32 ThrownAfterRun = 0;
	bool bLaunchAskedInRun = false;
	bool bLaunchHeldOverRun = false;
	/** Runs of the server's own (dashes) that ended with him in the air (dash_end_air). */
	int32 RunsEndedInAir = 0;
	int32 PlaceRefused = 0;
	/** Of them: in a move his client runs, within the move's own way of the place, with something solid between. */
	int32 PlaceBlocked = 0;
	/** The two counts at the last placing (ServerPlace), and the longest time of the moves checked at once while the
	 *  server waited for its place since then, in a move his client runs (tests: place_refused_last, place_blocked_last,
	 *  place_move_ms_most). */
	int32 PlaceRefusedAtPlace = 0;
	int32 PlaceBlockedAtPlace = 0;
	float PlaceMoveSecondsSeen = 0.f;
	/** A move TestChecksJoinedMs lets pass unchecked: the server's own run of it stands (read once, by
	 *  ServerShouldUseAuthoritativePosition, which the engine asks right after a check that found no fault). */
	bool bJoinedMovePassing = false;
	/** The move just checked ended where the server's own run of it ended, on the same ground: the server keeps its own place
	 *  for him, which spares it the placing and two looks for the ground (ServerShouldUseAuthoritativePosition; piece NN). */
	bool bEndsWithRun = false;
	/** Tests, his own client (MeasureKeys). */
	bool bKeysMeasured = false;
	double KeysSeconds = 0.0;
	double KeysWayMost = 0.0;
	FVector KeysFrom = FVector::ZeroVector;
	/** The server's combat has him dead (seen by the last check): he only lies where he fell, and the server keeps its
	 *  own place for him (ServerShouldUseAuthoritativePosition). */
	bool bServerHasDead = false;
	/** His own client: moves are not joined (SetMovesStandAlone), and how many more stand alone after that ended. */
	bool bMovesStandAlone = false;
	int32 MovesAloneLeft = 0;
	/** His own client: the stamp of the last move made before it let its saved moves go at a dash's end
	 *  (CloseMovesAtDashEnd; -1 before the first), and whether a correction has been taken since. For the trace of
	 *  what becomes of the server's corrections around that (ClientHandleMoveResponse). */
	float ClosedAtStamp = -1.f;
	bool bCorrectionTakenSinceClose = false;
	/** His own client: the server's corrections the engine took, all told (GetCorrectionsTaken). */
	int32 CorrectionsTaken = 0;
	/** ... and the saved moves that correction left are to be played again (counted when they are): its stamp, its
	 *  number among the corrections taken (a later correction taken before the replay is another's replay, counted as
	 *  such; an ordinary acknowledgement between them is not), whether the replay now running is counted (that one's or
	 *  the later one's), and the moves of it played so far, made after the end or before it. The moment of the real clock the end was (a minute later it is no longer
	 *  compared). */
	bool bReplayAfterCloseDue = false;
	float ReplayAfterCloseStamp = -1.f;
	int32 ReplayAfterCloseCorrection = 0;
	bool bCountingReplay = false;
	int32 ReplayedAfter = 0;
	int32 ReplayedBefore = 0;
	/** The saved moves there were to play again when that replay began. */
	int32 ReplaySaved = 0;
	double ClosedAtRealTime = 0.0;
	/** The drop's rule (ServerCheckClientError): the credit grows by the time since the last check at a fall's speed
	 *  with the clocks' tolerance, up to a burst's worth, the slack and the gap's part; a drop over it is refused and
	 *  takes nothing; a drop within it is taken off it. */
	static float GrowDropCredit(float Credit, float DropSpeed, float Tolerance, float Elapsed, float Kept, float Slack, float BunchGap);
	static bool DropFits(float Drop, float Credit);
	static float TakeDrop(float Credit, float Drop);
public:
	/** Tests (BSNetDropRule): the drop's rule at its edges with a fixed time between checks; the number of checks that
	 *  were wrong, how many were made (OutChecks: 12), and what each was. */
	static int32 TestDropRule(FString& OutTold, int32& OutChecks);
private:
	/** Is move stamp A later than B? A client's stamps begin anew from 0 now and then (MinTimeBetweenTimeStampResets):
	 *  a stamp more than half that below another is later than it, as the engine's own check of a stamp reads them. */
	bool IsStampAfter(float A, float B) const;
	/** The server runs him itself (a dash): BeginServerRun to EndServerRun. */
	bool bServerRun = false;
	bool bServerRunOver = false;
	double ServerRunSince = 0.0;
	double ServerRunOverAt = 0.0;
	/** The wait's end the beginning's word promised his client (GetServerRunDeadline). */
	double ServerRunPromised = 0.0;
	/** Holds the clock ended, not his client's word (GetServerRunsTimedOut: a test's count). */
	int32 ServerRunsTimedOut = 0;
	/** After a hold his client's word ended (bSkipMoves): moves stamped no later than this were made before it stood
	 *  at the dash's end (IsMoveFromBeforeRunEnd). In the server's count of his stamps; it goes back with the count
	 *  when his stamps begin anew (OnClientTimeStampResetDetected). */
	bool bSkipMoves = false;
	float SkipMovesUpTo = -1.f;
	bool IsMoveFromBeforeRunEnd(float ClientTimeStamp) const;
	/** The newest move's stamp the server had from him when the hold began, and when the dash ended here (the server
	 *  sent his client the end then: the word that answers it carries a stamp no older). */
	float StampAtRunBegin = -1.f;
	float StampAtRunOver = -1.f;
	/** How often his stamps began anew, and how often while the server ran him (tests' counts); how often by the time
	 *  his client was told the dash's end; and his words of a dash whose stamps were read one count later, or earlier. */
	int32 StampResets = 0;
	int32 StampResetsHeld = 0;
	int32 StampResetsAtRunOver = 0;
	int32 StampAhead = 0;
	int32 StampBack = 0;
	/** Ends a hold that is overdue, and sends his client the server's place. */
	void EndServerRunIfLate(double Now);
	void EndServerRun(bool bHeardFromClient, float ClientStamp = -1.f);
	/** Tests' counts (DescribeChecks): his moves heard here, and those left out as made before a dash's end (in all,
	 *  and since the last dash began). */
	/** Moves on foot, by how far the report was from the end of the server's own run: up to 0.1, 0.5, 1, 2, 5 cm and more. */
	int32 OffRun[6] = {};
	int32 EndedWithRun = 0;   // (bEndsWithRun)
	int32 MovesHeard = 0;
	int32 MovesLeftOut = 0;
	/** What his words of his moves cost the server: how many, all of them together, the longest; and within the one dealt
	 *  with now, the engine's run of his steps and the check of his place. Seconds. */
	int32 MoveWords = 0;
	double MoveWordsTook = 0.0;
	double MoveWordMost = 0.0;
	int32 ShortWords = 0;        // (those under a millisecond: a busy machine takes the processor away in the middle of one)
	double ShortWordsTook = 0.0;
	double RunTook = 0.0;
	double CheckTook = 0.0;
	int32 MovesLeftOutLast = 0;
	/** ... and his places refused when his last dash began (DescribeChecks: refused_last, those since). */
	int32 RefusedAtRunBegin = 0;
	/** His own client, a test (bTestKeepsShowMoves): the moves kept back, and when they go. */
	TArray<FSavedMovePtr> KeptMoves;
	double KeptMovesGoAt = 0.0;

	int32 Accepted = 0;
	int32 RefusedAll = 0;
	int32 Refused[static_cast<int32>(EBSMoveRefusal::Count)] = {};
	double NextRefusalLog = 0.0;
	int32 RefusalsNotLogged = 0;

	void DropUnseenParts();

	// Another player's hero on a client: how far the capsule still is from where the server has him.
	void EaseProxy(float DeltaSeconds);
	/** EaseProxy: its stop at a wall has been logged since the server's last word (once for each). */
	FVector EaseStopFor = FVector::ZeroVector;   // (bEaseStopSaid: the server's place that easing was for)
	bool bEaseStopSaid = false;
	/** The server's last word has him on the ground and still (walking, a speed of exactly 0), and nothing else moves him
	 *  here (root motion, a moving base, a launch). The server sends nothing more until he moves, so a fall or a step
	 *  up or down of this machine's own would never be put right. */
	bool ShouldHoldStanding() const;
	bool bHoldStanding = false;   // (during the engine's SimulatedTick only)

	bool bLookPastHeroes = false;   // (during HasGroundAt's second look only)
	bool bHeldStanding = false;   // (he was held in the last tick)
	bool bHadMode = false;        // (another's hero: this copy of him has had a way of moving here)
	/** He is held: if this machine has him off the place of the server's last word, he is brought there. */
	void PutHeldRight();
	/** He is held, the last whole step left him exactly where he was, and nothing new is heard of him: another step would
	 *  move nothing, and yet look for his floor. He rests from it, and takes one a few times a second all the same. */
	bool MayRest() const;
	/** After a whole step: may he rest from now on, and until when. */
	void TakeRest(bool bHeld, const FVector& Before);
	double RestUntil = 0.0;       // (0: he does not rest)
	FVector RestPlace = FVector::ZeroVector;
	FVector RestWord = FVector::ZeroVector;   // the server's place for him when the rest began
	float RestHeight = 0.f;       // his capsule's half height then (a hero in the saddle has another)
	bool bProxyEasing = false;
	FVector ProxyError = FVector::ZeroVector;
	FQuat ProxyRotation = FQuat::Identity;
	bool bProxyRotationKnown = false;
};
