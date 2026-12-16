#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BSStableSettings.h"
#include "BSStableAnimal.generated.h"

struct FBSMountSpec;

/**
 * An animal that stands at a stable, alive (task ai-001, 2 Dec 2026): a mount's own body on the animation it has as
 * an animal that walks free (UBSMountAnimInstance's stances), with no rider, no brain and no walking. It breathes,
 * shifts its weight, flicks an ear and swishes its tail by its idle clip, lowers its head to the grass or the manger,
 * lifts it to watch, looks to one side and the other and at a hero who comes near. Each has a pace and a clock of its
 * own, so no two move together.
 *
 * It is a character only because the body's animation reads a character (its motion, its capsule on the ground for
 * the hooves' fit): its movement is switched off and it stands where it was put. It stops a hero as the static horse
 * it replaces did; the camera passes it.
 */
UCLASS()
class BROKENSKY_API ABSStableAnimal : public ACharacter
{
	GENERATED_BODY()

public:
	ABSStableAnimal();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Make it the animal of this row on this mount's body. False if the body cannot be loaded (the caller removes it). Call right after spawning. */
	bool InitAnimal(const FBSStableAnimalSpec& InRow, const FBSMountSpec& Mount, int32 Seed);

	/** A hero offers it grass from his hand: it turns its head to him and lowers it, eats, and then looks at him. */
	void Feed(const AActor* By);

	FName GetAnimalId() const { return Row.Id; }
	FName GetMountId() const { return Row.Mount; }
	bool IsChoice() const { return Row.bChoice; }
	float GetNameHeight() const { return Row.NameHeight; }

	/** Where its hooves stand. */
	FVector GetFeet() const;

	/** "Idle", "Graze" or "Alert": the way it stands now. */
	FName GetStance() const { return Stance; }

	/** Where its head is now, -1 (to its left) to 1 (to its right). */
	float GetLook() const { return Look; }

	/** True while it eats from a hand. */
	bool IsFed() const;

	/** One line for tests: the way it stands, where it looks, its pace. */
	FString Describe() const;

	/**
	 * quests-002: the trail it leads a hero along (points on this level's ground, cm; the first is where it was made).
	 * Two points or more make its body walk; see FBSStableAnimalSpec::Trail. It leads from in front (quests-002-fix-1):
	 * about its row's LeadAhead before the hero along the trail, at his pace, its speed eased (TickLead).
	 */
	void SetTrail(const TArray<FVector>& Points);

	/** It rests at the trail's end and stays (the quest it leads to is done for this player); false: it leads again. */
	void SetResting(bool bInResting);

	/** The point of its trail it waits at, runs to or sits at; -1 without a trail. */
	int32 GetTrailPoint() const { return Trail.Num() > 1 ? TrailAt : -1; }

	/** Its trail's length over the ground, cm. */
	float GetTrailLength() const;

	/** "wait", "run", "sit", "home" or "" (no trail). */
	FString GetTrailState() const;

	/**
	 * The place along its trail (cm from the trail's start, over the ground) of the trail's point nearest to Where; 0
	 * without a trail. Behind the trail's start the places go on under zero, along the trail's first stretch.
	 */
	float GetTrailPlaceOf(const FVector& Where) const;

	/** Its own place along its trail. */
	float GetTrailPlace() const { return FMath::Max(GetTrailPlaceOf(GetFeet()), 0.f); }

	/** How far before a hero it keeps while it leads (its row's LeadAhead). */
	float GetLeadAhead() const { return Row.LeadAhead; }
	/** The fastest it runs while it leads (its row's LeadTopSpeed). */
	float GetLeadTopSpeed() const { return Row.LeadTopSpeed; }
	/** The hero it would lead now: the nearest pawn of a player of this machine, and how far he is; null for nobody. */
	const APawn* FindHero(float& OutDistance) const;

	/** The speed its leading asks of its body now, cm/s (0 the old way, which asks none). */
	float GetLeadSpeed() const { return LeadSpeed; }
	/** How far its eased speed has asked its body to go since it took its way, cm (the measure holds its steps against it). */
	float GetLeadTravel() const { return LeadTravel; }

private:
	enum class ETrail : uint8 { Wait, Run, Sit, Home };

	/** The old way (bs.OldWay.DogLead 1): from point to point, and a stop at each. */
	void TickTrail(float DeltaSeconds, double Now);
	/** quests-002-fix-1: it leads from in front, its speed eased. */
	void TickLead(float DeltaSeconds, double Now);
	/** Its movement and its clips' pace as the old way had them, or as the leading wants them. */
	void SetWay(bool bOld);
	/** The trail's point at this place, and the way the trail runs there. */
	FVector TrailPointAt(float Place, FVector* OutWay = nullptr) const;
	/** The place of the trail's point nearest to Where, between two places. */
	float PlaceNear(const FVector& Where, float From, float To) const;
	/** Its eased speed goes towards Target; never a step. */
	void EaseSpeed(float Target, float DeltaSeconds);
	/** Walks along the trail from its place through this frame at the frame's eased speed, on or back, round a hero who stands in its way. */
	void GoAlong(float Length, bool bBack, float DeltaSeconds, const APawn* InItsWay);
	void PlayClip(FName Clip, float PlayFor = -1.f);

	/** A sound of its row (CallSound, FedSound) where it stands; none plays nothing. */
	void PlaySound(FName Event) const;
	void TurnTo(const FVector& Where, float DeltaSeconds);
	/** Walks towards a point of the trail; true once it is there. */
	bool StepTo(int32 Point, float Speed);

	TArray<FVector> Trail;
	int32 TrailAt = 0;
	ETrail TrailState = ETrail::Wait;
	double NextBarkAt = 0.0;
	double LonelySince = -1.0;
	double SitLoopAt = 0.0;
	bool bResting = false;

	// ---- Leading from in front (quests-002-fix-1)
	/** Each point's place along the trail, cm from its start over the ground. */
	TArray<float> TrailPlaces;
	/** Its own place along the trail. */
	float LeadPlace = 0.f;
	/** The speed it asks of its body and how fast that changes: eased towards what the leading wants. */
	float LeadSpeed = 0.f;
	float LeadAccel = 0.f;
	/** The mean of its eased speed over this frame: what its body goes at through the frame (in a long frame the eased
	 *  speed changes by hundreds of cm/s; the body covers the ground the easing covered in its small steps). */
	float LeadMoveSpeed = 0.f;
	/** The ground its eased speed has asked of its body, cm. */
	float LeadTravel = 0.f;
	/** It is under way (a few centimetres of error do not make it shuffle). */
	bool bLeadGoing = false;
	/** Its eased speed runs back along the trail (going home). */
	bool bLeadBack = false;
	/** The side it turned to when it last looked back: -1 left, 1 right. */
	float LeadSide = 1.f;
	/** The side of a hero in its way it goes round him on: he on its left (1), on its right (-1); 0 while nobody is in its way. Held until it is clear of him. */
	float LeadPassSide = 0.f;
	/** It has left its calling place with a hero: from then a hero who got before it is still its own to lead. */
	bool bLeadBegun = false;
	/** It was told to rest (SetResting) before its first frame of leading: it is put at its trail's end. Told in
	 *  play with a player in sight, it runs there (no body jumps before a player's eyes). */
	bool bRestPlace = false;
	bool bLeadTicked = false;
	/** -1 until the first frame; then whether the old way runs (the switch is looked at every frame). */
	int32 WayIs = -1;

	void ChooseStance(double Now);
	void ChooseLook(double Now);
	void ShowStance(FName NewStance);

	FBSStableAnimalSpec Row;
	FRandomStream Random;
	FName Stance = TEXT("Idle");
	double NextStanceAt = 0.0;
	double NextLookAt = 0.0;
	double FedUntil = -1.0;
	double WatchUntil = -1.0;
	TWeakObjectPtr<const AActor> FedBy;
	/** Where the head is asked to be, -1 (left) to 1 (right), and where it is on its way there. */
	float LookWanted = 0.f;
	float Look = 0.f;
	float Pace = 1.f;
	float StartAt = 0.f;
	bool bStarted = false;
};
