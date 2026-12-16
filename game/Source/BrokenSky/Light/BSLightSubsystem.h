#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/TimerHandle.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Scene.h"
#include "SceneTypes.h"
#include "Containers/Ticker.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSLightSubsystem.generated.h"

class FJsonObject;
class FJsonValue;
class IConsoleVariable;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class USkyLightComponent;

/** The settings of one post-process volume that the light's file wrote over, kept to be given back. */
USTRUCT()
struct FBSLightOwnVolume
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<APostProcessVolume> Volume;

	/**
	 * A place for the values written over: only the settings named in Touched mean anything here. It is a property so
	 * that the garbage collector sees an asset such a value holds (a colour table) while the volume holds another.
	 */
	UPROPERTY()
	FPostProcessSettings Settings;

	/** The settings kept, by the engine's name. Each is kept once, just before it is first written. */
	TArray<FName> Touched;
};

/** A post-process material the light's file put on a volume, with the instance that carries the file's numbers. */
USTRUCT()
struct FBSLightMaterial
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<APostProcessVolume> Volume;

	UPROPERTY()
	FString Path;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Instance;

	/** The weight the file gave it last (1 until it gives one): what it gets again should it have to be put back on its volume. */
	UPROPERTY()
	float Weight = 1.f;
};

/**
 * The level's light as data (lane light, task light-001, 1 Dec 2026).
 *
 * The sun, the sky light, the fog and the post-process volumes of the zone are actors inside L_Zone.umap, which is
 * not in Git: every checkout has its own copy, and a value changed in one map reaches nobody else. So the values
 * that make the light right are kept in Content/BrokenSky/Data/light.json, and this subsystem writes them onto the
 * level's own actors when the world begins to play. The map is never saved with them: what the file names is the
 * game's light, whatever copy of the map a build was cooked from. When somebody owns the map again, the same
 * numbers can be baked into it (Tools/Light/README.md) and the file emptied.
 *
 * A target is one of the level's light actors, found by what the look's builders tagged it with:
 *   sun          the directional light that is the atmosphere's sun (Tools/Look/ue_setup_sky.py, tag BrokenSkyLook)
 *   sky_light    the sky light
 *   fog          the height fog
 *   look         the look's unbound post-process volume (tag BrokenSkyLook)
 *   sky_post     the sky lane's unbound volume (tag BrokenSkySky)
 *   grade        the colour table's unbound volume (tag BSGrade)
 *   places       every bound volume of Tools/Look/ue_look_places.py (tag BrokenSkyLookPlaces)
 *   place:<Name> the one of them nearest to the point the file gives under "places" (labels do not exist in a game)
 *   room:<Name>  the rooms' own volumes (light-006), made by this subsystem at every mesh "rooms.<Name>" names;
 *   rooms        all of them
 *
 * Foliage (light-006). "foliage" names a piece of a placed foliage mesh's name ("Tree_") and how its kind's shadow is
 * kept: "shadow_cache" rigid keeps a swaying tree's shadow in the virtual shadow maps' cache instead of drawing it
 * anew each frame (Lantern Wood at Epic: 52 fps with the engine's own behaviour, 60 without the trees' shadows or
 * wind); "wpo_disable_cm" is how far from the camera the wind still moves them. Written with the light, and given back
 * with it (each component's own two settings are kept before the first writing).
 *
 * Rooms. A room keeps
 * its own dark, outside the day's lift: "rooms" in the file names a building's mesh and a box in the mesh's own space
 * (its inside, under the roof). At every such mesh the subsystem puts an unbound post-process volume of its own
 * (priority 15: above the places' 12, under the colour table's 20), and each frame gives it the weight of where the camera stands: 1 inside the box,
 * falling to 0 at "blend_cm" outside it, as the engine blends a bound volume. Its values are the target room:<Name>
 * like any other target's (the shade lift's floor, the exposure). Nothing in the level changes.
 * A value is named by the engine's own property name (FilmToe, ColorGainShadows, LumenSkylightLeaking, Intensity,
 * LowerHemisphereColor, ...): a number, a list of three or four numbers for a colour, true or false, or null, which
 * on a post-process volume switches that setting's override off.
 *
 * A post-process material (light-002: the shade lift). The target "material:<volume target>:<asset path>", for one
 * "material:look:/Game/BrokenSky/Environment/Light/M_ShadeLift", puts that material on the volume as an instance
 * of its own, and its values are the material's parameters by their names (a number, or three or four numbers for
 * a colour) and Weight, the share it is blended in with. The volume's own list of materials is kept and given back
 * like any other setting, so the map's materials stay as they are.
 *
 * "levels" in the file names the levels it is for (L_Zone): any other level keeps the light its own map holds.
 *
 * The sun's height. "sun_below" in the file is a list of {"degrees": N, "targets": {...}}: while the sun stands
 * lower than N degrees (the admin panel's dusk, dawn and last light move it; the level's own sun is 22 up), that
 * entry's values are written on top of the day's. The lowest N that still holds wins. Dusk keeps its own mood this
 * way: what lifts a day's shade would turn a dusk, which is nearly all shade, into an overcast noon. The values
 * change in one step at that height; a sun that travels through the day would need them blended instead.
 *
 * Quality levels. "quality" in the file names a console variable (sg.GlobalIlluminationQuality, ...) and, for a
 * level of it, values that are written on top of the others while the variable has that level.
 *
 * Following. The subsystem listens to the sun's turning and to those console variables. Either one only asks for a
 * look on the next frame; that one look writes the light again when the layers on top of the day's values are no
 * longer the same (another band of the sun, a quality level that has values or has none). However often the sun
 * turns or a settings window sets its variables in a frame, the light is written once.
 *
 * What is written over is kept, value by value, at the moment it is first written, and given back value by value:
 * a setting this file does not name is never touched, whoever else changes it while the game runs.
 *
 * Nothing here ticks. BSLight* commands (BSLightCheats.h) show, try and switch the values in a running game.
 */
UCLASS()
class BROKENSKY_API UBSLightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSLightSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Reads light.json again and writes it onto the level (the map's own values first, so nothing of an older file stays). */
	void Reload();
	/** True: the file's light. False: the light the map itself holds, as it was cooked (for a before and an after in one game). */
	void SetApplied(bool bApply);
	bool IsApplied() const { return bApplied; }
	/**
	 * One value by hand, on top of what is there: for trying numbers in a running game. Values: numbers, or the word
	 * null. It stays until the light is written again: BSLightOwn, BSLightReload, another band of the sun, or a
	 * quality level that has values of its own coming or going (not a change between two levels that have none).
	 */
	bool SetValue(const FString& Target, const FString& Name, const FString& Values, FString& OutWhy);
	/** A value written as another system would write it: nothing is kept, so nothing gives it back. For tests of exactly that. */
	bool PokeValue(const FString& Target, const FString& Name, const FString& Values, FString& OutWhy);
	/** A value as it is on the level now, as numbers (of a target with several volumes: the first's). For a test's checks. */
	bool ReadValue(const FString& Target, const FString& Name, TArray<double>& Out, FString& OutWhy) const;
	/** The log gets what the file asked for and what took, or every value of the level's light actors as they are now. */
	void LogState() const;
	void LogLevel(bool bEverything) const;
	/** How many values the file's last writing set, and how many it could not. */
	int32 GetWritten() const { return Written; }
	int32 GetRefused() const { return Problems.Num(); }
	/** How many post-process materials the file has on volumes now: its own instances that still stand in their volume's list. */
	int32 GetMaterialCount() const;
	/** How many of the level's placed foliage components keep their shadows in the cache as a rigid thing now (a test's check that "foliage" is written and given back). */
	int32 GetRigidFoliageCount() const;

private:
	/** What a target's name stands for in this level: one of the three components, or post-process volumes. */
	struct FTargets
	{
		USkyLightComponent* Sky = nullptr;
		UDirectionalLightComponent* Sun = nullptr;
		UExponentialHeightFogComponent* Fog = nullptr;
		TArray<APostProcessVolume*> Volumes;
		bool IsEmpty() const { return !Sky && !Sun && !Fog && Volumes.Num() == 0; }
	};

	bool Load(FString& OutWhy);
	void GiveBack();
	void Write();
	void WriteSection(const TSharedPtr<FJsonObject>& Section, const FString& From);
	bool WriteValue(const FString& Target, const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy);
	/** Keeps a post-process setting of a volume and its override switch as they are now, unless it is kept already. True: kept now. */
	bool KeepSetting(APostProcessVolume* Volume, FName Name);
	/** Lets go of a setting kept a moment ago, when the writing it was kept for did not happen. */
	void ForgetSetting(APostProcessVolume* Volume, FName Name);
	static TSharedPtr<FJsonValue> ValueOf(const FString& Values, FString& OutWhy);
	/** "material:<volume target>:<asset path>" taken apart. False when the target is not of that kind. */
	static bool SplitMaterialTarget(const FString& Target, FString& OutVolumeTarget, FString& OutPath);
	bool WriteMaterial(const FString& VolumeTarget, const FString& Path, const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy);
	/** The instance of a post-process material on a volume: the one this subsystem put there, made now when there is none yet. */
	UMaterialInstanceDynamic* MaterialOn(APostProcessVolume* Volume, UMaterialInterface* Parent, const FString& Path, FString& OutWhy);
	/** The post-process material at a path, or null with the reason. A path that failed is not tried again in the same writing. */
	UMaterialInterface* LoadPostMaterial(const FString& Path, FString& OutWhy);
	/** Takes this subsystem's own material instances off their volumes, and nothing else out of the volumes' lists. */
	void DetachMaterials();
	/** A value of the clouds' shadows (the target "clouds"; light-007): a parameter of the sun's light function, written to an instance made here and laid on the sun. */
	bool WriteClouds(const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy);
	/** The sun gets its own light function back, if it still has the instance made here. */
	void GiveCloudsBack();
	FTargets Find(const FString& Target, FString& OutWhy) const;
	void Listen();
	void StopListening();
	void OnQualityChanged(IConsoleVariable* Variable);
	void OnSunMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport);
	/** A listener's call, from whatever thread: the look is asked for on the game thread. */
	void AskForCheck();
	/** Asks for one look at the layers on the next frame, however often it is called in this one. */
	void QueueCheck();
	void CheckLayers();
	/** Which entry of "sun_below" holds for the sun's height now (INDEX_NONE: none, the day's values), and that height. */
	int32 FindSunBand(float& OutDegrees) const;
	/** The layers on top of the day's values as one text: the sun's band, and each quality variable's level where the file has values for it. */
	FString LayersOf(int32 Band) const;
	/** Puts a volume of its own at every room the file names ("rooms"), and starts following the camera. */
	void MakeRooms();
	/** The placed foliage's shadow cache and wind reach by kind ("foliage"; light-006): written with the light, once until given back. */
	void ApplyFoliage();
	/** Each foliage component's own shadow cache and wind reach again (with the rest of the map's own light). */
	void GiveFoliageBack();
	/** Each frame: every room's volume gets the weight of where the camera stands. */
	bool UpdateRooms(float DeltaSeconds);

	TSharedPtr<FJsonObject> Data;
	bool bApplied = false;
	bool bGone = false;
	/** A world that draws nothing (a dedicated server's, also one in the editor): no light is written there. */
	bool bNoView = false;
	int32 Written = 0;
	TArray<FString> Problems;
	TArray<FString> Notes;

	/** The post-process settings written over, a volume at a time. Properties: see FBSLightOwnVolume. */
	UPROPERTY(Transient)
	TArray<FBSLightOwnVolume> OwnVolumes;

	/** The post-process materials put on volumes; they go when the values are given back. */
	UPROPERTY(Transient)
	TArray<FBSLightMaterial> Materials;

	/** Paths at which no post-process material was found in this writing (asked once, not once a parameter). */
	TSet<FString> MissingMaterials;

	/** The clouds' shadows (light-007): the instance of the sun's light function that holds the file's "clouds" values, and the sun's own material, kept to be given back. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudShade;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CloudShadeOwn;

	TWeakObjectPtr<UDirectionalLightComponent> CloudShadeSun;

	/** The other values written over (a component's, or a volume's own weight and priority), as numbers. */
	struct FOwnValue
	{
		TWeakObjectPtr<USkyLightComponent> Sky;
		TWeakObjectPtr<UDirectionalLightComponent> Sun;
		TWeakObjectPtr<UExponentialHeightFogComponent> Fog;
		TWeakObjectPtr<APostProcessVolume> Volume;
		FName Name;
		TArray<double> Numbers;
	};
	TArray<FOwnValue> OwnValues;

	TArray<TPair<IConsoleVariable*, FDelegateHandle>> Listening;

	/** The sun's height band and the layers the last writing used; the listener on the sun's turning; the look queued for the next frame. */
	int32 SunBand = INDEX_NONE;
	FString Layers;
	TWeakObjectPtr<UDirectionalLightComponent> ListenedSun;
	FDelegateHandle SunMovedHandle;
	FTimerHandle CheckHandle;
	bool bCheckQueued = false;

	/** A room's volume (light-006): where its mesh stands, its inside in the mesh's own space, and how far outside it the weight reaches 0. */
	struct FRoom
	{
		FString Name;
		TWeakObjectPtr<APostProcessVolume> Volume;
		FTransform Where;
		FBox Inside;
		float BlendCm = 150.f;
	};
	TArray<FRoom> Rooms;
	FTSTicker::FDelegateHandle RoomTicker;
	/** Where the camera stood the last time the weights were given (they are given again only when it moved). */
	FVector RoomCamera = FVector(TNumericLimits<float>::Max());
	/** The room whose box the shade lift's instances have (an index of Rooms), and how many instances there were then. */
	int32 RoomGiven = INDEX_NONE;
	int32 RoomGivenTo = 0;
	/** Whether the room mask was cleared because no room is left (so it is cleared once). */
	bool bRoomMaskCleared = false;
	/** What "foliage" changed, for the log. */
	FString FoliageNote;
	/** A foliage component's own settings, kept before "foliage" first wrote over them (the judge's read of light-006). */
	struct FFoliageOwn
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		EShadowCacheInvalidationBehavior ShadowCache = EShadowCacheInvalidationBehavior::Auto;
		int32 WpoDisableCm = 0;
	};
	TArray<FFoliageOwn> FoliageOwn;
	bool bFoliageApplied = false;
};
