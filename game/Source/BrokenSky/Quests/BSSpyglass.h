#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameFramework/CheatManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSSpyglass.generated.h"

class ACameraActor;
class APlayerController;
class UInputComponent;

/** The spyglass: tuning, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSSpyglassSettings]. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: the spyglass"))
class BROKENSKY_API UBSSpyglassSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSSpyglassSettings* Get() { return GetDefault<UBSSpyglassSettings>(); }

	/** The glass's field of view when it is opened, and the ends of the wheel's zoom. Degrees across the picture. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "1", ClampMax = "60", Units = "deg"))
	float StartFieldOfView = 12.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "1", ClampMax = "60", Units = "deg"))
	float MinFieldOfView = 4.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "1", ClampMax = "60", Units = "deg"))
	float MaxFieldOfView = 26.f;

	/** One notch of the wheel multiplies the field of view by this (in), or divides it (out). */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0.5", ClampMax = "0.99"))
	float ZoomStep = 0.82f;

	/** The glass turns this far to either side of the middle of its sights, and this far up and down. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "deg"))
	float YawMargin = 14.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "deg"))
	float PitchMargin = 7.f;

	/** The glass opens looking this far beside the first sight not yet found: the player finds it himself. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (Units = "deg"))
	float StartOffsetYaw = -4.f;

	/** A sight counts when it is held this long within AimShare of the lens's radius from its middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0.1", Units = "s"))
	float HoldSeconds = 1.2f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0.05", ClampMax = "1"))
	float AimShare = 0.22f;

	/** The eye: this high over the spyglass's foot and this far in front of it, so that the stand is behind the lens. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (Units = "cm"))
	float EyeHeight = 165.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (Units = "cm"))
	float EyeForward = 90.f;

	/**
	 * Nothing near may stand between the eye and a sight (the ledge's own rim, a rock, a wall): the eye goes forward a
	 * metre at a time, at most EyeForwardMost, until every sight's first ClearDistance is free, and then EyeClearMargin
	 * more, past what grows on the rim. If no place is clear it stays where it began.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "cm"))
	float EyeForwardMost = 2500.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "cm"))
	float ClearDistance = 15000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "cm"))
	float EyeClearMargin = 600.f;

	/** The lens's radius as a share of the picture's smaller side. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0.2", ClampMax = "0.5"))
	float LensShare = 0.45f;

	/** The mouse turns the glass as it turns the play camera at this field of view; narrower, it turns in proportion slower. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "10", Units = "deg"))
	float LookRateFieldOfView = 50.f;

	/**
	 * Where a sight is aimed when the quest's data gives it no point of its own ("aim" beside "looks_at"): the place's
	 * point on the ground (found by a trace down) and this much over it. By the sight's id (beacon, fall, spire).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass")
	TMap<FName, float> AimLift = { { FName(TEXT("spire")), -5200.f }, { FName(TEXT("fall")), -2200.f } };

	/** And this far to the right as seen from the glass (the Great Fall's water falls beside its place's point). */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass")
	TMap<FName, float> AimSide = { { FName(TEXT("fall")), 1500.f } };

	/** After this long with no sight found, a small mark on the lens's rim shows which way each one lies that is not in the lens. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "s"))
	float HintSeconds = 5.f;

	/** A sight's line stays on the glass this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "1", Units = "s"))
	float LineSeconds = 6.f;

	/** The F key that opened the glass is not read as "leave" for this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Spyglass", meta = (ClampMin = "0", Units = "s"))
	float LeaveKeyWait = 0.35f;
};

/** One sight of the open glass, for the interface and the tests. */
struct FBSSpyglassSight
{
	FName Id;
	FString Text;
	/** Where the glass must look for it. */
	FVector Aim = FVector::ZeroVector;
	bool bFound = false;
	/** Degrees between the middle of the glass and the sight now. */
	float OffDegrees = 0.f;
	/** Where it lies from the middle of the glass now: degrees to the right and degrees up. */
	float OffYaw = 0.f;
	float OffPitch = 0.f;
};

/** What the open glass shows now. */
struct FBSSpyglassView
{
	bool bOpen = false;
	float FieldOfView = 12.f;
	float Yaw = 0.f;
	float Pitch = 0.f;
	TArray<FBSSpyglassSight> Sights;
	/** The sight being held in the middle now (-1: none) and how much of HoldSeconds is done, 0 to 1. */
	int32 Held = INDEX_NONE;
	float HeldShare = 0.f;
	/** The last sight's line and when it was found (the world's seconds; -1000: none yet). */
	FString Line;
	double LineAt = -1000.0;
	/** When the glass was opened (the world's seconds). */
	double OpenedAt = -1000.0;
	/** Half the lens's angle across the picture now, in degrees: a sight further off than this is outside the lens. */
	float LensHalfAngle = 3.f;
	/** How far the hero has moved since it was opened, in centimetres (he must not). */
	float HeroMoved = 0.f;
};

/**
 * A spyglass the hero looks through (Ilyra's, on the Long Look): the camera goes into the glass, zoomed towards the far
 * sights of the quest's objective; the mouse turns it within limits, the wheel zooms; a sight held in the middle of the
 * lens for a moment counts, and its line is shown. F or Escape leaves it. While it is open the hero does not move, the
 * play camera keeps its place, and nothing else moves the view; if something else takes the view (the photo camera, the
 * title, the loading screen), a fight begins or he dies, the glass closes by itself.
 *
 * The quests open it (UBSQuestSubsystem::DoUse on a thing whose objective has sights) and count its sights
 * (CountSight); the player's controller hands it the mouse (TickLook); the interface draws the lens (SBSSpyglassLayer).
 */
UCLASS()
class BROKENSKY_API UBSSpyglassSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSSpyglassSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Look through the glass that stands at GlassPoint, for this objective's sights. False (with the reason in the red line): not now. */
	bool Open(FName QuestId, FName ObjectiveId, const FVector& GlassPoint);
	void Close(const TCHAR* Why);
	bool IsOpen() const { return View.bOpen; }
	/** The player sees through the glass's own camera now (not only any camera). */
	bool IsViewOnGlass() const;
	const FBSSpyglassView& GetView() const { return View; }

	/**
	 * The player's controller calls this each frame after its play camera has read the mouse: what the mouse turned the
	 * control rotation by since the glass opened turns the glass instead (slower in proportion to the zoom), and the
	 * control rotation is put back, so the play camera looks where it did when the glass is left.
	 */
	void TickLook(APlayerController& Controller, float DeltaTime);

	/** Tests: look straight at a sight (by id, or its number from 1), or at an angle; zoom to a field of view. */
	bool AimAt(const FString& Sight, float OffYaw = 0.f, float OffPitch = 0.f);
	void SetFieldOfView(float Degrees);
	void LogStatus() const;

private:
	UFUNCTION()
	void OnLeaveKey();
	UFUNCTION()
	void OnEscapeKey();
	UFUNCTION()
	void OnZoomIn();
	UFUNCTION()
	void OnZoomOut();

	void ApplyView();
	void ClampView();
	/** Half the lens's angle across the picture now, in degrees. */
	float LensHalfAngle() const;

public:
	/** Online: the server did not count this sight of the glass that is open now (he stepped away, or it came too
	 *  soon): it is to be held again. A sight of another quest's or objective's glass changes nothing. */
	void Unfind(FName InQuestId, FName InObjectiveId, FName SightId);
	/** Online: the server's book came. Every sight of the open glass that the book has counted is found in the lens. */
	void TakeFound();

private:
	bool TraceGround(const FVector& At, FVector& OutGround) const;

	FBSSpyglassView View;
	FName QuestId;
	FName ObjectiveId;
	FVector Eye = FVector::ZeroVector;
	float YawMin = 0.f;
	float YawMax = 0.f;
	float PitchMin = 0.f;
	float PitchMax = 0.f;
	float HoldLeft = 0.f;
	/** The control rotation when the glass opened: the mouse's turning is read against it and it is put back. */
	FRotator HeldControl = FRotator::ZeroRotator;
	/** The control rotation the glass works against while it is open: the same yaw with a level pitch, so that the play
	 *  camera's pitch limits never swallow a drag (a hero who looked straight down when he opened it). */
	FRotator WorkControl = FRotator::ZeroRotator;
	/** The glass hid the hero from the view itself (he was not hidden already). */
	bool bHidPawn = false;
	bool bHoldBegun = false;
	FVector PawnAtOpen = FVector::ZeroVector;
	double OpenedReal = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> Input;

	TWeakObjectPtr<APlayerController> Player;
	TWeakObjectPtr<AActor> HiddenPawn;
};

/** The spyglass's test commands (Tools/Tests/quests_spyglass*.txt). Pass every parameter in a test script. */
UCLASS()
class BROKENSKY_API UBSSpyglassCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** status (the view, each sight's place and how far off the middle it is), or close. It is opened as a player opens it: F at the glass (BSUIKey F, BSQuestUseAt ob_spyglass 1). */
	UFUNCTION(Exec)
	void BSSpyglass(const FString& What);

	/** Look straight at a sight (beacon, fall, spire, or 1 to 3), OffYaw and OffPitch degrees beside it. */
	UFUNCTION(Exec)
	void BSSpyglassAim(const FString& Sight, float OffYaw = 0.f, float OffPitch = 0.f);

	UFUNCTION(Exec)
	void BSSpyglassZoom(float FieldOfView = 12.f);

	/**
	 * A test's check, an Error in the log if not: open 1|0; found.<sight> 1|0; count <n> (sights found); fov <degrees>
	 * (within a tenth); view glass|hero (what the player sees through); hud 1|0 (the HUD's unit frame is drawn);
	 * held <sight>|none; yaw <degrees> and pitch <degrees> (within a quarter); moved <cm> (the hero has moved no further
	 * since it was opened); menu 1|0 (the Escape menu is open).
	 */
	UFUNCTION(Exec)
	void BSSpyglassExpect(const FString& What, const FString& Value);
};
