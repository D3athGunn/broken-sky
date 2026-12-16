#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BSShellGame.generated.h"

class UCameraComponent;
class UMaterialInterface;
class UStaticMeshComponent;
class APlayerController;

/** Where a round of the shell game is. */
enum class EBSShellPhase : uint8
{
	/** No round: the cups stand in a row, the ball beside them. */
	Idle,
	/** A cup lifts, the ball rolls under it, the cup comes down. */
	Placing,
	/** The cups swap places, fast. */
	Shuffling,
	/** The hero chooses a cup: a click on it, its number's key, or the Interact key on the cup that is lit. */
	Picking,
	/** The cup he chose lifts: empty. Then the one with the ball. */
	Revealing,
	/** The round is over; the table waits to be left. */
	Over
};

/**
 * The swindler's table in Highcrown's Gate Court (task quests-002, 6 Dec 2026, the swindler): a rickety table with
 * three wooden cups and a grey ball with red bands, the stool he sits on, and the camera a round is seen through.
 *
 * A round: StartRound, then Pick once the cups
 * stop. The cup picked lifts and is empty; then the swindler's own cup lifts, and the ball is there.
 *
 * Choosing: the cups wear a lighter wood than the table (SetCupLook), the cup the pointer is on or the keys chose is
 * lit (SetLit: it lifts a little and wears a bright outline), and the cup chosen keeps the outline while the cups lift.
 * `bs.OldWay.Shell 1` shows the round as it was before that task (the table's wood on the cups, no outline), for its
 * before pictures only.
 *
 * The actor only shows and times the round. The quests (BSQuestSwindle.cpp) take the stake, cut the camera to it and
 * back, hand it the hero's choice (UBSShellPick hears his mouse and keys) and hear the round's end. Its +X faces the hero's side of the table; the swindler sits
 * on the other side, facing +X. It belongs to the one player of this game (single player, as the quests are in stage 1).
 */
UCLASS(NotPlaceable)
class BROKENSKY_API ABSShellGame : public AActor
{
	GENERATED_BODY()

public:
	ABSShellGame();

	virtual void Tick(float DeltaSeconds) override;

	/** The meshes and the round's length. A seed makes the swaps the same every time (a test's pictures). */
	void Setup(const FSoftObjectPath& TableMesh, const FSoftObjectPath& CupMesh, const FSoftObjectPath& BallMesh, const FSoftObjectPath& StoolMesh,
		float InShuffleSeconds, int32 Seed);

	/** A new round from the cups' row. False while one runs. */
	bool StartRound();

	/** The hero chooses the cup in slot 0, 1 or 2 (from his left). False unless the round waits for it. */
	bool Pick(int32 Slot);

	/** The slot of the cup under a point of the screen (pixels), or INDEX_NONE. */
	int32 SlotAtScreen(const APlayerController* Controller, float X, float Y) const;
	/** The place of a cup's slot in the picture (its middle, half way up) and how far around it a press is the cup's, pixels; false when it is not in the picture. */
	bool CupOnScreen(const APlayerController* Controller, int32 Slot, FVector2D& OutMiddle, double& OutReach) const;
	/** The middle of the cup in a slot now, in the world (a test clicks there). */
	FVector GetCupMiddle(int32 Slot) const;

	/**
	 * The cups' own wood, lighter than the table's, on their material slot WoodSlot, and the outline a lit cup wears.
	 * Either may be empty: the mesh's own wood then, or no outline.
	 *
	 * The outline is a shell of its own (OutlineShell): the cup's mesh once more on the lit cup, in the outline's
	 * material, which pushes it out along its normals and keeps only the faces seen from inside. It is not an overlay
	 * material on the cup: the cups are Nanite meshes, and an overlay material on one drew nothing (7 Dec 2026).
	 */
	void SetCupLook(const FSoftObjectPath& Wood, FName WoodSlot, const FSoftObjectPath& Outline);

	/** The cup that is lit while the round waits for a pick (the pointer is on it, or the keys chose it): it lifts a little and wears the outline. INDEX_NONE for none. */
	void SetLit(int32 Slot) { HoveredSlot = Slot; }
	int32 GetLit() const { return Phase == EBSShellPhase::Picking ? HoveredSlot : INDEX_NONE; }
	/** The slot of the cup that is to wear the outline now (the lit one, then the one chosen), or INDEX_NONE. */
	int32 GetOutlinedSlot() const;
	/** The slot of the cup the outline's shell is on and shown now, or INDEX_NONE (what a test asks for). */
	int32 GetOutlineShownSlot() const;
	/** True if the cups wear the lighter wood now, and if a lit cup has an outline to wear. */
	bool HasCupWood() const { return CupWood != nullptr && !IsOldWay(); }
	bool HasOutline() const { return CupOutline != nullptr && !IsOldWay(); }
	/** The cups' own wood as it was loaded (null: none set), for a test that looks at what each cup really wears. */
	const UMaterialInterface* GetCupWood() const { return CupWood; }
	/** The cup mesh's material slot the wood goes into, by name (a test reads that very slot). */
	FName GetCupWoodSlot() const { return CupWoodSlot; }

	/** bs.OldWay.Shell 1: the round as it was before quests-002-fix-1 (for that task's before pictures). */
	static bool IsOldWay();

	/** The round ends now, whatever it does (the hero walked away, a save was loaded). The cups go back to their row. */
	void StopRound();

	EBSShellPhase GetPhase() const { return Phase; }
	bool IsRoundRunning() const { return Phase != EBSShellPhase::Idle && Phase != EBSShellPhase::Over; }
	bool IsWaitingForPick() const { return Phase == EBSShellPhase::Picking; }
	/** The slot the ball was under when the hero chose, his slot, and the slot it was shown under in the end. */
	int32 GetBallSlotAtPick() const { return BallSlotAtPick; }
	int32 GetPickedSlot() const { return PickedSlot; }
	int32 GetShownSlot() const { return BallSlot; }
	int32 GetSwaps() const { return Swaps; }
	/** Seconds since the round's phase began. */
	float GetPhaseSeconds() const { return PhaseTime; }

	/** Where the hero stands to play (level), and the way he faces there. */
	FVector GetPlayerSpot() const;
	float GetPlayerYaw() const;

	UCameraComponent* GetCamera() const { return Camera; }

private:
	struct FSwap
	{
		int32 A = 0;
		int32 B = 1;
		float Seconds = 0.3f;
	};

	FVector SlotLocal(int32 Slot) const;
	void PlaceCups();
	void SetPhase(EBSShellPhase NewPhase);
	void StartSwap();
	/** A cup lifted by Lift (0 down, 1 up), tipped towards the hero to show what is under it. */
	void PoseCup(int32 Cup, const FVector& Base, float Lift);
	/** The cups' wood and the outline as they should be now (the old way: the mesh's own wood, no outline). */
	void ApplyLook();

	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TObjectPtr<UStaticMeshComponent> Table;

	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TObjectPtr<UStaticMeshComponent> Stool;

	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TArray<TObjectPtr<UStaticMeshComponent>> Cups;

	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CupWood;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CupOutline;

	/** The outline's shell: the cup's mesh in the outline's material, on the cup that wears it; hidden while none does. */
	UPROPERTY(VisibleAnywhere, Category = "Shell game")
	TObjectPtr<UStaticMeshComponent> OutlineShell;

	FName CupWoodSlot;
	/** What ApplyLook last put on: 1 the old way, 0 the new, -1 nothing yet; and the cup that wears the outline. */
	int32 LookIs = -1;
	int32 OutlinedCup = INDEX_NONE;

	EBSShellPhase Phase = EBSShellPhase::Idle;
	float PhaseTime = 0.f;
	float ShuffleSeconds = 4.f;
	FRandomStream Random;

	/** Which cup stands in each slot. */
	int32 CupInSlot[3] = { 0, 1, 2 };
	/** The slot the ball is under. */
	int32 BallSlot = 1;
	int32 BallSlotAtPick = INDEX_NONE;
	int32 PickedSlot = INDEX_NONE;
	int32 HoveredSlot = INDEX_NONE;
	float HoverLift[3] = { 0.f, 0.f, 0.f };

	FSwap Exchange;
	float SwapTime = 0.f;
	int32 Swaps = 0;
	/** Where the ball lies before a round (local). */
	FVector BallRest = FVector::ZeroVector;
	float BallTurn = 0.f;
};
