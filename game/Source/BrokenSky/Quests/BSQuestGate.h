#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BSQuestGate.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** How a gate of light looks: one value under [/Script/BrokenSky.BSQuestSettings], Gate=(...). */
USTRUCT(BlueprintType)
struct FBSQuestGateLook
{
	GENERATED_BODY()

	/** The arch across the way: how wide between its feet and how high at its top. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "100", Units = "cm"))
	float Width = 1020.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "100", Units = "cm"))
	float Height = 640.f;

	/** How thick the arch's line of light is, and of how many straight pieces it is made. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1", Units = "cm"))
	float Tube = 30.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "6", ClampMax = "48"))
	int32 Pieces = 22;

	/** The column of light over the arch's top, seen from far off: its width and its height. 0 high: none. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1", Units = "cm"))
	float BeamWidth = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float BeamHeight = 6000.f;

	/** The light's colour, and how many times brighter than white it is drawn (the bloom makes the glow). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FLinearColor Colour = FLinearColor(1.f, 0.42f, 0.03f);

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1"))
	float Brightness = 1.25f;

	/** The column is this much dimmer than the arch, so that the arch stays the brightest thing. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0.05", ClampMax = "1"))
	float BeamShare = 0.8f;

	/** It breathes: so many times a second, by this share of its brightness. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0"))
	float PulseHz = 0.7f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", ClampMax = "0.9"))
	float PulseShare = 0.3f;

	/** The light it throws on the ground under it: how strong (the engine's unitless number) and how far. 0: none. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0"))
	float LightIntensity = 60000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "100", Units = "cm"))
	float LightRadius = 1800.f;

	/** It comes up within this time when it is lit. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0.05", Units = "s"))
	float LightSeconds = 0.5f;

	/** Passed: it flares to this many times its size and brightness and is gone within this time. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0.1", Units = "s"))
	float BurstSeconds = 0.7f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1"))
	float BurstScale = 1.35f;

	/** A ring in the air (a glide's ring to fly through) in place of an arch that stands on the ground: its middle this high over its place. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (Units = "cm"))
	float RingRise = 0.f;

	/**
	 * The gate after the next one (lap-001; 4 Dec 2026: the loop's direction reads at a glance): the same arch, dim,
	 * thinner, still, with a low dim column and no light thrown.
	 */
	static FBSQuestGateLook Faint()
	{
		FBSQuestGateLook Look;
		Look.Tube = 18.f;
		Look.BeamWidth = 30.f;
		Look.BeamHeight = 2500.f;
		Look.Colour = FLinearColor(0.42f, 0.18f, 0.02f);
		Look.Brightness = 1.f;
		Look.BeamShare = 0.6f;
		Look.PulseShare = 0.f;
		Look.LightIntensity = 0.f;
		return Look;
	}

	/** A landing ring of light that lies on the grass (First Wind's landing, lap-001): gold, still, with no column. Its
	 *  Width is set from the ring of poles it lies under. */
	static FBSQuestGateLook Landing()
	{
		FBSQuestGateLook Look;
		Look.Width = 2400.f;
		Look.Tube = 35.f;
		Look.Pieces = 32;
		Look.BeamHeight = 0.f;
		Look.Colour = FLinearColor(1.f, 0.72f, 0.18f);
		Look.Brightness = 1.4f;
		Look.PulseShare = 0.15f;
		Look.PulseHz = 0.4f;
		Look.LightIntensity = 0.f;
		return Look;
	}
};

/**
 * A gate of light at the one point a quest has the player pass next:
 * a glowing arch across the way with a column of light over it that shows from far off. Only the next point has one;
 * passed, it flares and is gone, and the quests make the next. A ring in the air for a glide's ring.
 *
 * A stand-in of plain shapes and the engine's unlit material, like the beacon's fire (ABSQuestObject::SetFire): the
 * look is the lane fx's to replace with an effect of its own in the style of its quest-step marker.
 */
UCLASS()
class BROKENSKY_API ABSQuestGate : public AActor
{
	GENERATED_BODY()

public:
	ABSQuestGate();

	virtual void Tick(float DeltaSeconds) override;

	/** Build it. bRing: a whole ring whose middle is RingRise over the actor's place; else an arch that stands on it. */
	void Setup(const FBSQuestGateLook& InLook, bool bInRing);

	/** Passed: it flares and is gone (the actor removes itself). */
	void Burst();

	bool IsBursting() const { return bBursting; }

	/** True when the arch and the column are there to be seen. OutWhat says what is. */
	bool IsShown(FString& OutWhat) const;

private:
	UStaticMeshComponent* MakePiece(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInstanceDynamic* Dye);
	void Shine(float Share, float Size);

	UPROPERTY(VisibleAnywhere, Category = "Quest")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Arch;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Beam;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ArchDye;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BeamDye;

	/** The engine's cylinder and its unlit material with one colour ("Color"), held by the class for a packaged build. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cylinder;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> LightMaterial;

	FBSQuestGateLook Look;
	bool bRing = false;
	bool bBursting = false;
	float Age = 0.f;
	float BurstAge = 0.f;
};
