#pragma once

#include "CoreMinimal.h"
#include "BSHeroCharacter.h"
#include "BSUITypes.h"
#include "BSNpcCharacter.generated.h"

struct FBSNpcSpec;

/**
 * A person of the zone: a reeve, an innkeeper, a trainer, a guard. The body is a hero's (the same meshes by race
 * and sex through the game settings' PersonBodies rows, the same animation class), so a person stands, turns on the
 * spot and looks about with the hero's clips. Nobody possesses it: it stands where the people's subsystem
 * (BSNpcSubsystem) puts it and turns where that says. Its name plate is its own (IBSNameplateUnit): name, the
 * title under it, and a quest marker when the quests give one.
 */
UCLASS()
class BROKENSKY_API ABSNpcCharacter : public ABSHeroCharacter
{
	GENERATED_BODY()

public:
	ABSNpcCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** The people's subsystem, every frame for each body: a person whose facing is not reached yet ticks again. */
	void WakeIfTurning();

	/** Who this is. Call between SpawnActorDeferred and FinishSpawning: the body is chosen when play begins. */
	void InitNpc(const FBSNpcSpec& Spec, int32 InPersonIndex, FName RaceId, bool bInFemale);

	/** A mesh of their own to wear in place of the hero's body of their race and sex (npc_bodies.json), and its scale. Call before FinishSpawning. */
	void SetOwnBody(const FSoftObjectPath& InMesh, float InScale) { OwnMesh = InMesh; OwnScale = InScale; }

	/** True if the mesh of their own was found and is worn. */
	bool WearsOwnBody() const { return bWearsOwnBody; }

	// IBSNameplateUnit (through the hero): a person has a plate of their own, and an id
	virtual bool GetNameplateInfo(FBSNameplateInfo& Out) const override;
	virtual bool HasOwnNameplate() const override { return true; }
	virtual FName GetPersonId() const override { return NpcId; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	FName GetNpcId() const { return NpcId; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	const FString& GetNpcName() const { return Identity.Name; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	const FString& GetNpcTitle() const { return Title; }

	/** The person's index in the people's subsystem. */
	int32 GetPersonIndex() const { return PersonIndex; }

	/** A kit piece over the name (marker_quest_available, marker_quest_turnin), or none. The quests set it. */
	UFUNCTION(BlueprintCallable, Category = "NPC")
	void SetMarker(FName NewMarker) { Marker = NewMarker; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	FName GetMarker() const { return Marker; }

	/** The plate sits this far above the top of the capsule. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC", meta = (Units = "cm"))
	float PlateLift = 28.f;

	/** A person with a quest marker shows the plate to this distance (0: the interface's own distance). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC", meta = (ClampMin = "0", Units = "cm"))
	float MarkerVisibleDistance = 7000.f;

private:
	FName NpcId;
	FString Title;
	FName Marker;
	int32 PersonIndex = INDEX_NONE;
	FSoftObjectPath OwnMesh;
	float OwnScale = 1.f;
	bool bWearsOwnBody = false;
};
