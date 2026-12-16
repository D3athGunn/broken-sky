#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSLanterns.generated.h"

class AActor;
class FJsonObject;
class IConsoleVariable;
class UDirectionalLightComponent;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The lanterns light (lane light, task light-005, 3 Dec 2026).
 *
 * build 3.3: "These posts with a lamp that should shine do not shine. They must be real light sources, giving
 * a small, soft light." The lantern meshes (Dawnglade's lamp posts, the Riftway's gate, Highcrown's lamp posts and
 * the Falls Bridge's lanterns, the Skysteps' lit lamps) only glow: their glass is emissive and lights nothing round
 * it. This subsystem puts one small warm point light at the glass of every lantern of the level, from the list in
 * Content/BrokenSky/Data/light.json under "lanterns": for each mesh, where its lanterns' glass is in the mesh's own
 * space. It finds them when play begins, on every static mesh component of the level (an instanced one: every
 * instance), so no map has to be saved with lights in it and every checkout's copy of the map gets them.
 *
 * The lights follow the sun's height (the admin panel's dusk, dawn and last light turn the sun; the level's own sun
 * stands 22 degrees up): at full strength below "full_below_degrees", a smooth step up to "on_below_degrees", and
 * above it "day_share" of that strength (light-008: a gentle warm touch near the lantern in the afternoon) until the
 * sun stands "day_off_degrees" high (none at noon). They cast no shadows, reach "radius_cm", and fade out between
 * "fade_from_m" and "draw_m" from the camera. A quality level can switch them off and leave the glass's glow alone
 * ("off_at": a console variable and its levels, Low by default).
 *
 * Fires: the meshes under "fires" in the same
 * file (the smithy's forge) get a stronger, warmer light at their fire that burns by day and by night, reaches the
 * room's walls and the people at it, and casts shadows; its look is "fires"' own colour, candelas, radius_cm, shadows.
 *
 * A quest that lights a lamp (ABSQuestObject shows its lit mesh) says so through FBSWorldSignals::ShownMeshChanged
 * (Core/BSWorldSignals.h): the lanterns are found again on the next frame, so the lamp shines at once.
 *
 * Nothing here ticks: the sun's turning and the console variable only ask for one look on the next frame.
 * BSLanterns (BSLightCheats.h) says what stands where; BSLanternsExpect checks it in a test.
 */
UCLASS()
class BROKENSKY_API UBSLanternSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSLanternSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Finds the lanterns again (a quest's lamp that was lit since) and sets their strength for the sun as it stands. */
	void Refresh();
	/** Reads light.json again (and the variant bs.Light.Variant names), then finds and lights them again. BSLightReload calls it. */
	void Reload();
	/** The log gets the count by mesh, the sun's height, the strength and why the lights are off when they are. */
	void LogState() const;

	int32 NumLights() const { return Lights.Num(); }
	/** How many lights are drawn now (0 by day, at a quality level that has them off, or when none were found). */
	int32 NumShining() const;

	/** How many of the lights are fires' (light.json "fires": a forge, a hearth), and how many of those are drawn now. */
	/** How many lights of one mesh's glass (its asset's name, "SM_SkystepsLamp_Lit") are drawn now. */
	int32 NumShiningOf(const FString& MeshName) const;
	int32 NumFires() const;
	int32 NumFiresShining() const;
	/** A look tried by hand (BSLanternsSet): who is "fire" or "lantern"; what is candelas, radius, source, indirect, shadows, day (the day's share), colour_r/g/b. */
	bool SetLook(const FString& Who, const FString& What, float Value, FString& OutWhy);
	float GetStrength() const { return Strength; }
	float GetSunDegrees() const { return SunDegrees; }

private:
	struct FKind
	{
		FSoftObjectPath Mesh;
		TArray<FVector> Glass;
		int32 Found = 0;
		/** A fire's (light.json "fires"): lit by day and night, its own colour, strength, reach and shadows. */
		bool bFire = false;
		/** If any: only the meshes standing within 10 m of one of these points (x, y in cm) count ("near_cm"). */
		TArray<FVector2D> Near;
		/** This mesh's lanterns shine with this share of the lanterns' candelas ("share"; light-look-001: the smithy's
		 *  lantern hangs beside the smith, so a lamp post's strength floods her). Fires ignore it. */
		float Share = 1.f;
		/** Places where this mesh's lanterns shine with another share ("share_in": [x, y, radius, share] in cm; light-look-001:
		 *  the city's lamp standards light the Falls Bridge's stone more strongly than the great stair's). The first that
		 *  holds a lantern counts. */
		TArray<FVector4f> ShareIn;
	};

	/** How a fire's light is made (light.json "fires"; light-006). */
	struct FFireLook
	{
		FLinearColor Colour = FLinearColor(1.f, 0.55f, 0.25f);
		float Candelas = 120.f;
		float RadiusCm = 900.f;
		float SourceRadiusCm = 20.f;
		float FadeFromM = 60.f;
		float DrawM = 90.f;
		float IndirectIntensity = 1.f;
		/** How much the fire's light glows in the volumetric fog (light.json "volumetric"; 0: none). */
		float Volumetric = 0.f;
		bool bShadows = true;
	};

	bool LoadMeshes(const TSharedPtr<FJsonObject>& Section, const TCHAR* PointsField, bool bFire);
	static bool IsNear(const FKind& Kind, const FVector& Where);
	void OnShownMeshChanged(UStaticMeshComponent* Component, const UStaticMesh* Was);

	bool Load(FString& OutWhy);
	void FindLanterns();
	void Apply();
	void AskForLook();
	void Listen();
	void StopListening();
	void OnSunMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport);
	void OnVariableChanged(IConsoleVariable* Variable);
	bool IsOffAtThisQuality(FString& OutWhy) const;

	/**
	 * Everything Load reads from light.json. Each reading begins from these numbers, so a variant's number does not stay
	 * when the variant goes, and a file that fails part way leaves the lights' settings as they were (the judge's read of
	 * light-006).
	 */
	struct FSettings
	{
		TArray<FKind> Kinds;
		FFireLook Fire;
		IConsoleVariable* OffVariable = nullptr;
		TArray<int32> OffLevels;
		FLinearColor Colour = FLinearColor(1.f, 0.72f, 0.42f);
		float Candelas = 6.f;
		float RadiusCm = 800.f;
		float SourceRadiusCm = 6.f;
		float FadeFromM = 45.f;
		float DrawM = 70.f;
		float OnBelowDegrees = 12.f;
		float FullBelowDegrees = 4.f;
		/**
		 * light-008: the share of the night's strength a lantern keeps by day, while the sun stands no
		 * higher than DayOffDegrees less 10 (the level's own sun is 22 degrees up), fading to none at DayOffDegrees.
		 * 0: dark by day, as before.
		 */
		float DayShare = 0.f;
		float DayOffDegrees = 40.f;
		float IndirectIntensity = 1.f;
		/** How much a lantern's light glows in the volumetric fog, a small halo (light.json "volumetric"; 0: none). */
		float Volumetric = 0.f;
		/**
		 * 0: a lantern's light falls off with the square of the distance, candelas holding its candelas, as before. Above
		 * 0: an even pool that fades to nothing at radius_cm with this exponent, with no hot spot on what hangs by the
		 * glass, and candelas holds the pool's strength under the lantern instead (light.json "falloff_exponent";
		 * light-look-001).
		 */
		float FalloffExponent = 0.f;
		/** The variant whose numbers are on top, for the log (empty: none). */
		FString VariantNote;
	};
	FSettings Settings;
	/** Reads light.json into Settings (Load begins it from the defaults and puts the old ones back if it fails). */
	bool ReadFile(FString& OutWhy);
	/** Whether a mesh is one whose glass or fire gets a light. */
	bool IsLanternMesh(const UStaticMesh* Mesh) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	/** For each light in Lights: whether it is a fire's, and the index of its kind in Settings.Kinds. */
	TArray<bool> LightIsFire;
	TArray<int32> LightKind;
	/** For each light in Lights: its share of the lanterns' candelas (its kind's share, or the share of the place it stands in). */
	TArray<float> LightShare;
	FDelegateHandle ShownMeshHandle;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	TWeakObjectPtr<UDirectionalLightComponent> Sun;
	FDelegateHandle SunMovedHandle;
	FDelegateHandle VariableHandle;
	bool bLoaded = false;
	bool bLookAsked = false;
	bool bFindAsked = false;
	bool bGone = false;
	/** A world that draws nothing (a dedicated server's, also one in the editor): no lantern lights there. */
	bool bNoView = false;
	float Strength = 0.f;
	float SunDegrees = 90.f;
	FString OffWhy;
};
