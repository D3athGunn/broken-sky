#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "BSBeaconEye.generated.h"

class APawn;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;
struct FBSQuestFire;

/** What the eye looks at now. */
enum class EBSEyeGaze : uint8
{
	Land,   // a point of the land round the tower
	Thing,  // a creature, a person or an AI player near the tower
	Player, // the player's hero
	Told,   // a test told it to look at the player (BSBeaconEyeLook)
};

/**
 * The beacon's watching eye (task fx-003, lane light, 5 Dec 2026). A floating eye that moves and looks round replaces the beam into the sky of build 3.3. The moment the player lights the beacon, and how it looks while it burns, are new since build 3.4.
 *
 * It takes the place of the quests' stand-in fire (a cone, a ball and a beam 90 m high) on a thing that burns once used
 * (FBSQuestFire with bEye): the beacon on Kestrel Watch. The beacon's state is the quest's (the world's state
 * beacon_lit), and the eye shows it:
 *   - dark: the eye rests just over the bowl with its lids shut, a thin seam of light between them, and turns slowly
 *     towards a player who comes near; its rings' runes
 *     are dark, it gives no light and shows nothing over the tower or from far off;
 *   - the moment it is lit, in front of the player who brought the lens: it lifts over his head, the runes of its
 *     ring light up one after another, the lids crack and open wide into his camera with a short flare, and it holds
 *     there while a ring of runes spreads out round it; then it climbs over the tower, glancing round twice, and looks
 *     down at him. A player who comes later, or from further than NearCm, finds it simply awake;
 *   - lit: it floats with a slow bob, looks round the land, lingers on what moves near the tower (a creature, a person,
 *     an AI player), now and then looks at the player, blinks, and now and then its pupil narrows to a slit; the pupil
 *     leads each turn a little.
 *     From far off it is a small steady glint (a quad that faces the camera and keeps its size on the screen,
 *     M_BeaconEyeGlint), not a beam. At night it glows a little more (the sun's height, UBSLanternSubsystem).
 *
 * Its light is the fire's small light (FBSQuestFire: at most 60 cd and 6 m, steady, shadows, nothing for the bounced
 * light; knowledge/light.md, "A fire's light stays at the fire"): it hangs under the eye and reaches the tower's top a
 * little. Nothing else it has lights the world: its pieces give nothing to the bounced light or the distance fields.
 *
 * One object, a few meshes; the materials draw the iris, the lids and the runes (Tools/Light/ue_build_beacon_eye.py).
 * It moves every frame only for a camera nearer than NearCm; further off ten times a second, and from FarCm on it is
 * still and only its glint is drawn. A dedicated server makes none of it (ABSQuestObject keeps the state there).
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSBeaconEyeComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UBSBeaconEyeComponent();

	/** Makes its pieces once, for the row's look. FootZ: the bowl's middle over the owner's place (cm). */
	void Build(const FBSQuestFire& Fire, float FootZ);

	/** Lit or dark. bMoment: it wakes now (the player lit it), else it is simply so (made in the level already lit). */
	void SetAwake(bool bInAwake, bool bMoment);
	bool IsAwake() const { return bAwake; }
	bool IsWaking() const { return bAwake && Age < WakeSeconds; }

	/** Every piece made and shown as its state needs (awake: open, runes lit, glint and light on; asleep: shut, dark).
	 *  True only when awake and whole. OutWhat says what is there. */
	bool IsShown(FString& OutWhat) const;

	/** A test's switch: false hides every piece and the light and stops its ticking; true shows them as the state wants. */
	void SetShown(bool bOn);

	/** Look at the player for Seconds from now (0: go back to looking round). bCount: count it among its own looks (a
	 *  test's order, BSBeaconEyeLook, is not counted, so that BSBeaconEyeExpect counts only what it chose itself). */
	void LookAtPlayer(float Seconds, bool bCount = true);

	/** Its state in words, for BSBeaconEye: open, gaze, what it looks at, the counts, glow, night, distance. */
	FString Describe() const;

	int32 GetBlinks() const { return Blinks; }
	int32 GetLooks() const { return Looks; }
	int32 GetPlayerLooks() const { return PlayerLooks; }
	int32 GetThingLooks() const { return ThingLooks; }
	int32 GetNarrows() const { return Narrows; }
	float GetOpen() const { return Open; }
	const UPointLightComponent* GetLight() const { return Light; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** A camera nearer than this sees it move every frame; up to FarCm ten times a second; further off it is still. */
	static constexpr float NearCm = 12000.f;
	static constexpr float FarCm = 60000.f;
	/** The moment of waking: it lifts LiftCm over where it rests in LiftSeconds (over the head of the player at the
	 *  brazier), opens there and holds while its ring of runes spreads, climbs to its height from ClimbFrom for
	 *  ClimbSeconds, and the moment ends a little after. */
	static constexpr float LiftCm = 130.f;
	static constexpr float LiftSeconds = 0.5f;
	static constexpr float ClimbFrom = 2.4f;
	static constexpr float ClimbSeconds = 2.6f;
	static constexpr float WakeSeconds = 5.5f;
	/** It looks at the player only while he is nearer than this (80 m: one coming up the road below the tower too), and at
	 * things nearer than ThingCm. */
	static constexpr float PlayerCm = 8000.f;
	static constexpr float ThingCm = 6000.f;

private:
	UStaticMeshComponent* MakePiece(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material, USceneComponent* Parent, bool bShadow,
		TObjectPtr<UMaterialInstanceDynamic>& OutDye);
	void PickGaze(float Now);
	bool GazeTarget(FVector& OutAt) const;
	void Turn(float DeltaTime);
	void Pose(float DeltaTime);
	void Paint();
	/** Each piece shown or hidden as the state, the distance and a test's switch want. */
	void ShowPieces();
	float NightShare() const;
	double CameraDistance() const;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Float;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ball;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Halo;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Burst;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Glint;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Embers;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EyeDye;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingDye;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HaloDye;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BurstDye;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlintDye;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EmberDye;

	bool bBuilt = false;
	bool bAwake = false;
	bool bStill = false;          // the camera is further than FarCm: it stands still and only the glint is drawn
	bool bShownSwitch = true;     // a test's switch (SetShown)
	float Size = 230.f;
	float Height = 1320.f;        // its middle while it watches, over the owner's place
	float Low = 140.f;            // and while it is dark, resting over the bowl
	float Candelas = 16.f;
	FName WakeSound;
	float Age = 100.f;            // since it woke (or was made lit)
	float Clock = 0.f;            // its own time, for the bob and the rings
	float Glow = 0.1f;            // 0.1 asleep, 1 awake
	float Open = 0.f;             // the lids now: 0 shut, 1 open (a blink takes them down for a moment)
	float BaseOpen = 0.f;         // the lids as the state wants them, without the blinks
	float Rise = 0.f;             // 0 resting over the bowl (the glint is off), 1 at its height
	float Lift = 0.f;             // the moment's first lift over the rest, 0 .. 1 (LiftCm)
	float LightZ = -1.f;          // where its light was put last (it does not follow the bob: a shadowed light that moves costs)
	float PaintedNight = -1.f;    // the night share the far, still eye was painted with
	float ShiftX = 0.f;           // the iris led towards where it turns (M_BeaconEye's ShiftX, ShiftY)
	float ShiftY = 0.f;
	float HaloSpin = 0.f;
	int32 WakeStep = 0;           // the moment's looks: 1 the player, 2 and 3 round the land, 4 the player again
	bool bSounded = true;         // the moment's sound was played
	float Flare = 0.f;
	float RuneSweep = 0.f;        // how far round the ring its runes are lit
	float PupilW = 0.12f;
	float Night = 0.f;
	float NightWait = 0.f;
	// The gaze, in the world: where it looks (yaw, pitch) and how fast it turns; where it wants to look.
	float Yaw = 0.f;
	float Pitch = -15.f;
	float YawSpeed = 0.f;
	float PitchSpeed = 0.f;
	float WantYaw = 0.f;
	float WantPitch = -15.f;
	EBSEyeGaze Gaze = EBSEyeGaze::Land;
	TWeakObjectPtr<APawn> GazeActor;
	float GazeUntil = 0.f;
	float ToldUntil = 0.f;
	float LastPlayerLook = -100.f;
	float NextBlink = 3.f;
	float BlinkAge = -1.f;
	float NextNarrow = 8.f;
	float NarrowAge = -1.f;
	int32 Blinks = 0;
	int32 Looks = 0;
	int32 PlayerLooks = 0;
	int32 ThingLooks = 0;
	int32 Narrows = 0;
	FRandomStream Random;
};
