#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BSUITypes.h"
#include "BSQuestSettings.h"
#include "BSQuestObject.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** How a thing looks until it has a mesh of its own: one or two of the engine's plain shapes in a colour. */
struct FBSQuestObjectLook
{
	/** 0 cube, 1 cylinder, 2 cone, 3 sphere. A shape is 100 cm across and high at scale 1. */
	int32 Shape = 0;
	FVector Scale = FVector(0.5);
	FLinearColor Colour = FLinearColor(0.8f, 0.7f, 0.2f);
	/** -1 for no second piece. */
	int32 TopShape = -1;
	FVector TopScale = FVector(0.3);
	/** The second piece's middle above the ground. */
	float TopHeight = 100.f;
	FVector TopOffset = FVector::ZeroVector;
	FLinearColor TopColour = FLinearColor(0.8f, 0.7f, 0.2f);
	/** The second piece's colour (the first's if there is none) once the thing is lit, passed or used. */
	FLinearColor SpentColour = FLinearColor(1.f, 0.8f, 0.3f);
	/** It turns slowly while it can be used (a shard that catches the eye). */
	bool bTurns = false;
	/** Degrees it leans (a shard half buried). */
	float Lean = 0.f;

	static FBSQuestObjectLook For(FName ObjectId);
	float Height() const;
};

/**
 * A thing of the world a quest has the player pick up, use, ride past or lead: a sky shard, the sixth chair, a
 * lamp of the Skysteps, the lost lamb. A plain stand-in in the engine's shapes until the art lanes make its
 * mesh (BSQuestSettings::ObjectMeshes wires one as text). It blocks nothing. While a quest wants it, it has a
 * name over it; the quests' subsystem (BSQuestSubsystem) decides that, places it, and hears F and the right click.
 */
UCLASS()
class BROKENSKY_API ABSQuestObject : public AActor, public IBSNameplateUnit
{
	GENERATED_BODY()

public:
	ABSQuestObject();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** An actor that stands and goes with this thing (the ring of light on the ground of First Wind's landing, lap-001). */
	void SetCompanion(AActor* InCompanion) { Companion = InCompanion; }
	AActor* GetCompanion() const { return Companion.Get(); }

	/** What it is. OwnMesh, if given, takes the stand-in's place. */
	void Setup(FName InObjectId, int32 InThingIndex, const FString& InName, const FBSQuestObjectLook& InLook, UStaticMesh* OwnMesh, float OwnScale, float OwnYaw);

	/** A thing whose body is another's (one of the stable's animals): no mesh of its own, only its name PlateHeight over its place. */
	void SetupNamed(FName InObjectId, int32 InThingIndex, const FString& InName, float InPlateHeight);
	/** The level's model this thing is (a notice board): its name is not hidden by its own model. */
	void SetModel(const class UPrimitiveComponent* InModel) { ModelUnder = InModel; }
	/** The animal this thing is the name of: the name and the icon stand over it. */
	void SetBodyOf(const AActor* InBody) { BodyUnder = InBody; }
	/** How far a thing made by SetupNamed has its name over the top of what it names. */
	void SetNameAbove(float Above) { NamedAbove = Above; }
	/** It is a model of the level (SetModel), and that model is still there. */
	bool IsModelOfLevel() const { return ModelUnder.IsValid(); }

	/** How far over the top of its own body a thing's name hangs. */
	static constexpr float NameOverTop = 30.f;

	/** Where its name hangs, whether a quest wants it now or not: over the middle of its own body, NameOverTop over
	 *  its top (task hud-001: a mesh's pivot is its foot or a corner as often as its middle; a mark's name hung over
	 *  its pole's foot, half a metre off the middle of the pole with its banner). A thing with no body of its own, and
	 *  a stand-in that turns, have it PlateHeight over their place. */
	FVector GetNamePoint() const;
	/** The box of its own body in the world: its mesh (a mark's pole and banner together), or its stand-in's pieces.
	 *  False for a thing that is only a name over another's body (a notice board, one of the stable's animals). */
	bool GetBodyBox(FBox& Out) const;

	/** A mark seen from afar: a pole with its banner hung at BannerOffset from the pole's foot (both at Scale). No pole: the plain look. */
	void SetupMark(FName InObjectId, int32 InThingIndex, const FString& InName, UStaticMesh* Pole, UStaticMesh* Banner, const FVector& BannerOffset, float Scale);

	/** The data's own words for its name ("sky shard"): its name over it is these in the player's language where they have a translation. */
	void SetDataName(const FString& InDataName) { DataName = InDataName; }

	/** bUsable: a quest wants it now (the name shows, it may turn). bSpent: lit, passed or used up. */
	void SetState(bool bInUsable, bool bInSpent);

	/** What an open step of a quest needs of it now: bGlow plays Effect at it (a thing to gather), Marker is the kit's
	 *  piece over its name (a thing to use), or none. */
	void SetNeed(bool bGlow, FName Marker, const FSoftObjectPath& Effect);
	/** Its glow burns now (a thing an open quest wants gathered). */
	bool IsNeedGlowing() const { return bNeedGlow && NeedEffect != nullptr; }
	/** The kit's piece over its name while a step wants it used; none otherwise. */
	FName GetNeedMarker() const { return NeedMarker; }

	/** The own mesh it shows while spent (a lamp's lit glass, a passed post); null: the same mesh either way. */
	void SetSpentMesh(UStaticMesh* InSpentMesh);

	/** Plays Effect on it for as long as it stands (ObjectMeshes' Effect: the dreambloom's shimmer). */
	void SetOwnEffect(const FSoftObjectPath& Effect);
	bool HasOwnEffect() const { return OwnEffect != nullptr; }

	/**
	 * The stand-in for the fire of a thing that burns once used (the settings' Fires): on or off. Seen dark first and
	 * then lit, it catches (it flares and settles, the beam stands up); made in the level already lit, it burns.
	 * A row with bEye (the beacon, fx-003) has the watching eye instead: shut while dark, it wakes when lit.
	 */
	void SetFire(const FBSQuestFire& Fire, bool bOn);

	/** The beacon's watching eye, if its row has one (made the first time the quests look at the thing). */
	class UBSBeaconEyeComponent* GetEye() const { return Eye; }

	bool IsBurning() const { return bFire; }

	/** True when the fire's stand-in is there to be seen: each of its pieces made, in the world, shown, with a mesh and a size. OutWhat says what is there. */
	bool IsFireShown(FString& OutWhat) const;

	// IBSNameplateUnit
	virtual bool GetNameplateInfo(FBSNameplateInfo& Out) const override;
	/** As far as its name or its marker shows, while a quest wants it (a landing ring's middle is seen from the wall). */
	virtual float GetNameplateReach() const override;

	UFUNCTION(BlueprintPure, Category = "Quest")
	FName GetObjectId() const { return ObjectId; }

	int32 GetThingIndex() const { return ThingIndex; }
	bool IsUsable() const { return bUsable; }
	bool IsSpent() const { return bSpent; }
	bool HasOwnMesh() const { return bOwnMesh; }
	/** A plain stand-in that turns on its axis: its name stays over the axis (the middle of its box would circle). */
	bool TurnsAsStandIn() const { return Look.bTurns && !bOwnMesh; }
	/** The mesh its body shows now, and its own meshes as made and as spent (null for a plain stand-in): for the checks. */
	const UStaticMesh* GetShownMesh() const;
	/** Where its body stands and how it is turned, for the hand that takes it (Animation/BSHandWork.h). */
	FTransform GetBodyPlace() const;
	const UStaticMesh* GetOwnMeshShown() const { return OwnMeshShown; }
	const UStaticMesh* GetOwnMeshSpent() const { return OwnMeshSpent; }

	/** The name shows this far (0: the interface's own distance). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float NameVisibleDistance = 3500.f;

	/** While a step wants it used, its name and the marker over it show at least this far: as far as a person's quest
	 *  marker (ABSNpcCharacter::MarkerVisibleDistance), so that the hero sees where to run (board-001). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float MarkerVisibleDistance = 7000.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Quest")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Quest")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Quest")
	TObjectPtr<UStaticMeshComponent> Top;

private:
	void Paint(UStaticMeshComponent* Piece, const FLinearColor& Colour);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Paints;

	/** The engine's plain shapes and their material, held by the class so that a packaged build has them: cube, cylinder, cone, sphere. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> ShapeMeshes[4];

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	/** The fire's stand-in: made the first time the thing burns. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Flame;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Heart;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Beam;

	UPROPERTY(Transient)
	TObjectPtr<class UPointLightComponent> Glow;

	/** The watching eye (FBSQuestFire::bEye): made the first time, dark or lit. */
	UPROPERTY(Transient)
	TObjectPtr<class UBSBeaconEyeComponent> Eye;

	/** The engine's unlit material with one colour ("Color"), held by the class for a packaged build. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FireMaterial;

	/** Its own mesh as made, and the one it shows while spent (both null for a plain stand-in). */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> OwnMeshShown;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> OwnMeshSpent;

	UStaticMeshComponent* MakeFirePiece(const TCHAR* Name, int32 Shape, const FLinearColor& Colour);
	/** Sizes the fire for its age; bStill: at its size, with no flicker (far off). */
	void PlaceFire(bool bStill = false);

	FBSQuestFire FireLook;
	bool bFire = false;
	bool bFireKnown = false;
	float FireAge = 0.f;
	/** Far off: until its next flicker; it stands still at its size (and is not placed again until a player comes nearer). */
	float FireWait = 0.f;
	bool bFireStill = false;
	/** The beam has stood up to its height: it is not moved again. */
	bool bBeamStood = false;

	FName ObjectId;
	FString ShownName;
	FString DataName;
	FBSQuestObjectLook Look;
	int32 ThingIndex = INDEX_NONE;
	float PlateHeight = 120.f;
	TWeakObjectPtr<const class UPrimitiveComponent> ModelUnder;
	TWeakObjectPtr<const AActor> BodyUnder;
	float NamedAbove = 0.f;
	bool bUsable = false;
	bool bSpent = false;
	bool bOwnMesh = false;
	/** The step's marker over its name, or none; the effect of a thing a quest wants gathered, while it plays. */
	FName NeedMarker;
	bool bNeedGlow = false;
	/** How often its glow was asked for and could not be made (SetNeed gives up after three). */
	int32 NeedTries = 0;
	UPROPERTY()
	TObjectPtr<class UNiagaraComponent> NeedEffect;
	/** What plays on it while it stands, wanted or not (SetOwnEffect). */
	UPROPERTY()
	TObjectPtr<class UNiagaraComponent> OwnEffect;

private:
	/** Goes when this thing goes. */
	TWeakObjectPtr<AActor> Companion;
};
