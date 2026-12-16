#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/CheatManager.h"
#include "BSGroundFitCheats.generated.h"

class UBSGroundFitAnimInstance;
class USkeletalMeshComponent;

/**
 * The test commands of the ground fit (BSGroundFit.h), on the console and in test scripts (Tools/Tests/anim_ground_*.txt).
 * A cheat manager extension: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 *
 * Who is "hero" (the player's hero on foot) or "mount" (the mount under him).
 */
UCLASS()
class BROKENSKY_API UBSGroundFitCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers(UWorld* World);

	virtual void BeginDestroy() override;

	/** 0: the clips alone, level on every slope. 1: the fit. 2: the body alone (no feet). 3: the feet alone (no pitch). */
	UFUNCTION(Exec)
	void BSGround(int32 Mode = 1);

	/** Reads Content/BrokenSky/Data/ground.json again; every body takes its profile anew. */
	UFUNCTION(Exec)
	void BSGroundReload();

	UFUNCTION(Exec)
	void BSGroundLog(int32 On = 1);

	/** The hero's and his mount's fit: profile, legs, weights, the ground's line, every foot. */
	UFUNCTION(Exec)
	void BSGroundStatus();

	/** The bones the profiles name, on the hero's and his mount's mesh: each bone's parent and its place in the mesh's space now. */
	UFUNCTION(Exec)
	void BSGroundBones();

	/** From now the feet and the body are measured afresh, every frame, on the pose that was drawn (BSGroundExpect reads it). */
	UFUNCTION(Exec)
	void BSGroundMark(int32 On = 1);

	/**
	 * A check line that says yes or NO (a NO is an error line). What:
	 * weight (0 to 1); pitch, roll (the body's, as written into the pose, degrees); ground_pitch, ground_roll (the
	 * ground's under the body, measured apart from the fit); pitch_err, roll_err (mean difference between the two
	 * since the mark, degrees), pitch_err_now; gap_max, gap_mean (how far a planted foot was from the surface under it,
	 * centimetres, measured on the drawn pose with a trace of its own), gap_share (0 to 1: planted feet more than 2 cm
	 * off), under_max (the deepest any foot went under the surface), short_max (the farthest a planted leg ended short of its
	 * place), drop, drop_max (how far the body sank for a foot to reach), planted (how many planted feet were measured),
	 * ask_gap_max (how far the place the ground was asked for lay from where a foot turned out to be), lean, lean_max (the
	 * lean into a turn, degrees), sink_max (the deepest a landing sank the body), climb_share (the share of the level
	 * speed kept on this climb), cam_min, cam_max (the nearest and the farthest the camera was from the hero's capsule
	 * since the mark, whoever is asked for).
	 */
	UFUNCTION(Exec)
	void BSGroundExpect(const FString& Who, const FString& What, float Min = 0.f, float Max = 0.f);

	/** What the fit cost since the last call: traces on the game thread, solves on the workers, per frame. */
	UFUNCTION(Exec)
	void BSGroundCost();

	/**
	 * A check line, yes or NO, for a client joined to a server with bs.GroundOnWorker 2: since the last BSGroundCost (or
	 * this command) the ground under the body of the hero named Who, or under his mount, was asked for both ways in at
	 * least Frames frames, he was at a told flight of stairs in at least OnStair more (there the game thread asks), and
	 * nobody's two results differed in any digit.
	 */
	UFUNCTION(Exec)
	void BSGroundExpectSame(const FString& Who, int32 Frames = 100, int32 OnStair = 0);

	/** How many bodies of the world have a profile, are fitted now, fitted with feet, and how far the farthest is. */
	UFUNCTION(Exec)
	void BSGroundWho();

	/**
	 * The ground ahead of the hero as the fit sees it: from Behind cm behind him to Ahead cm ahead, every Step cm, Side cm
	 * to his right: the height of the simple collision and of the complex one over his capsule's bottom, and what was hit.
	 */
	UFUNCTION(Exec)
	void BSGroundProbe(float Ahead = 400.f, float Step = 10.f, float Side = 0.f, float Behind = 50.f);

	/** Puts the hero on the topmost ground at X Y, facing Yaw (a place whose height the script does not know). */
	UFUNCTION(Exec)
	void BSGroundGo(float X, float Y, float Yaw = 0.f);

	/**
	 * A test flight of stairs: its foot at X Y Z, climbing along Yaw. Ramp 1: the treads are seen but not walked on and a
	 * ramp along their edges carries the capsule (the city's stairs); 0: the capsule climbs the steps themselves.
	 */
	UFUNCTION(Exec)
	void BSGroundStair(float X, float Y, float Z, float Yaw, int32 Steps = 12, float Rise = 30.f, float Run = 52.f, float Width = 500.f, int32 Ramp = 1);

	/** A test slab: its near edge's middle at X Y Z, Length long along Yaw, pitched up by Pitch and rolled by Roll degrees. */
	UFUNCTION(Exec)
	void BSGroundSlab(float X, float Y, float Z, float Yaw, float Pitch, float Roll, float Length = 1200.f, float Width = 600.f);

	/** Takes the test stairs and slabs away. */
	UFUNCTION(Exec)
	void BSGroundClear();

	/** Writes down where the hero's capsule goes for Seconds, under a label. */
	UFUNCTION(Exec)
	void BSGroundPath(const FString& Label, float Seconds = 3.f);

	/** Says yes if path A never lies farther than MaxCm from path B's line (the fit does not move the capsule). */
	UFUNCTION(Exec)
	void BSGroundPathSame(const FString& A, const FString& B, float MaxCm = 2.f);

	/** One line a frame for the hero and his mount while they are measured (BSGroundMark): every leg's clip height over
	 *  its sole, the ground wanted and taken, the gap as measured, held or not. For reading a flight of stairs frame by frame. */
	UFUNCTION(Exec)
	void BSGroundTrace(int32 On = 1);

	/** While measured (BSGroundMark): a frame in which a planted foot is read more than Cm off its ground is held still
	 *  and photographed (Saved/Tests/<Name>_<n>.png), with a line that names the leg and its numbers; Most pictures at
	 *  most, a third of a second apart. For looking at the measure's worst frames instead of believing them. Cm 0: off. */
	UFUNCTION(Exec)
	void BSGroundShotOver(float Cm, int32 Most, const FString& Name);

	/** Says yes if the world runs at its own speed and no frame is held for a picture (BSGroundShotOver holds the
	 *  world's time for three frames a picture: a test's last line, so that no test leaves a slowed world behind). */
	UFUNCTION(Exec)
	void BSGroundTime();

	/** Changes one number of ground.json's settings in the running game (place_feet, place_max_cm, stride_to_tread,
	 *  foot_up_seconds, ...), until the next BSGroundReload. */
	UFUNCTION(Exec)
	void BSGroundSet(const FString& Key, float Value);

	/** The wall ahead: how far the hero's mount is drawn back from it now, and how far its foremost bone's skin still
	 *  stands in it (yes: 3 cm at most). On foot it says so. */
	UFUNCTION(Exec)
	void BSGroundNose();

	/** Slower on a climb on or off in the running game (the file's switch is DefaultGame.ini's bSlowerOnClimb). */
	UFUNCTION(Exec)
	void BSGroundClimb(int32 On = 1);

	/** The share of his speed a hero on foot and a mount lose on the steepest climb, in the running game (the file's
	 *  numbers are DefaultGame.ini's LossOnFoot and LossMounted). */
	UFUNCTION(Exec)
	void BSGroundClimbLoss(float OnFoot, float Mounted);

private:
	struct FWatch
	{
		int32 Frames = 0;
		int32 Planted = 0;
		int32 PlantedOff = 0;
		double GapSum = 0.0;
		float GapMax = 0.f;
		float UnderMax = 0.f;
		float ShortMax = 0.f;
		float DropMax = 0.f;
		float AskGapMax = 0.f;
		float LeanMax = 0.f;
		float SinkMax = 0.f;
		float CamMin = 1.e9f;
		float CamMax = 0.f;

		/** Per leg: seconds since the clip put the foot down, whether it has come within 2 cm of its ground since, and
		 *  the longest any foot took to (settle_max). */
		float DownFor[4] = { 0.f, 0.f, 0.f, 0.f };
		bool bDown[4] = { false, false, false, false };
		bool bSettled[4] = { false, false, false, false };
		float SettleMax = 0.f;

		/** The settle window (the comb, 22 Nov). A foot takes its ground in foot_up_seconds and foot_down_seconds: the
		 *  frames of the first SettleWindow seconds after the clip puts it down, and after the fit's own ground under it
		 *  changes by more than a hand (a riser passes under a low foot), are a foot settling, which settle_max judges.
		 *  They are counted here (Settling) and left out of gap_max, under_max and the mean: a foot that is still off
		 *  after the window counts there as before. Per leg: the window's seconds left, the fit's ground the frame before. */
		float WindowLeft[4] = { 0.f, 0.f, 0.f, 0.f };
		/** GROUND7: the seconds a foot has been counted as settling since it last stood within 2 cm of its ground (two
		 *  windows at most), the worst gap among the settling frames (printed with every line), and a planted foot's
		 *  farthest way up or down from one frame to the next (jump_max). */
		float SettleSpent[4] = { 0.f, 0.f, 0.f, 0.f };
		float SettlingWorst = 0.f;
		double ZBefore[4] = { 0.0, 0.0, 0.0, 0.0 };
		bool bZBefore[4] = { false, false, false, false };
		float JumpMax = 0.f;
		float GroundBefore[4] = { 0.f, 0.f, 0.f, 0.f };
		bool bGroundBefore[4] = { false, false, false, false };
		int32 Settling = 0;
		double PitchErrSum = 0.0;
		double RollErrSum = 0.0;
		float PitchErrNow = 0.f;
		float GroundPitch = 0.f;
		float GroundRoll = 0.f;

		/** This frame's planted foot farthest off its ground, and its numbers as text (BSGroundShotOver). */
		float OverNow = 0.f;
		FString OverText;
	};

	/** The settle window's length: the limit the tests give settle_max. */
	static constexpr float SettleWindow = 0.05f;

	bool TickWatch(float DeltaSeconds);
	void Measure(const USkeletalMeshComponent* Mesh, const UBSGroundFitAnimInstance* Body, FWatch& Watch) const;
	void EnsureTicker();

	FWatch HeroWatch;
	FWatch MountWatch;
	bool bWatching = false;
	bool bTrace = false;

	/** BSGroundShotOver: the limit, the pictures left, the frames the game is still held for, the speed to give back. */
	float ShotOverCm = 0.f;
	int32 ShotsLeft = 0;
	int32 ShotsTaken = 0;
	int32 HeldFrames = 0;
	float HeldDilation = 1.f;
	/** The world whose time is held and when (the clock): ReleaseHold gives it back from every way out. */
	TWeakObjectPtr<UWorld> HeldWorld;
	double HeldSince = 0.0;
	void ReleaseHold();
	double LastShotAt = -1.0;
	FString ShotName;

	TMap<FString, TArray<FVector>> Paths;
	FString PathLabel;
	float PathSeconds = 0.f;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Rigs;

	FTSTicker::FDelegateHandle Ticker;
};
