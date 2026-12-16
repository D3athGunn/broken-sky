#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BSGraphics.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

/**
 * The graphics settings: the engine's own (UGameUserSettings and the scalability groups of Config/DefaultScalability.ini)
 * behind the names the settings window uses, and the part the engine does not do for this world by itself.
 *
 * Levels are 0 Low, 1 Medium, 2 High, 3 Epic. Epic is the game as it was before there were settings: the scalability
 * file changes nothing at that level, and nothing here touches the world at it. The default is Epic everywhere, the
 * engine's own resolution scale, no frame cap and V-sync off: what the engine gives a player with no saved settings.
 *
 * What the engine does not do by itself: the zone's foliage (trees, rocks, cliffs, flowers) was placed with no cull
 * distance and with density scaling off, and the world map is not in Git, so the placed instances are not re-saved.
 * Instead, when a level is ready and whenever the settings change, every foliage component gets an end cull distance
 * from the view distance level (small plants a nearer one than trees and rocks), and the small plants without
 * collision follow foliage.DensityScale. At Epic the components are as the map has them.
 *
 * An unattended run (every test) starts at the defaults and ignores what is saved, unless -BSUserSettings is given
 * (play in the editor is left at the quality the editor's user chose),
 * so that one test's settings never change another's pictures or frame times. Such a run never changes its window
 * (unless it is given -BSWindowSettings: the test of the window's size).
 * The engine writes the settings to the player's file at every exit (UGameEngine::PreExit), a test's too: so such a
 * run keeps what the file held when it began and writes that back in its last moment. A test that ends at Low leaves
 * the next player's game as it was.
 */
UCLASS()
class BROKENSKY_API UBSGraphicsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Not on a dedicated server: it draws nothing. */
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UBSGraphicsSubsystem* Get(const UObject* WorldContext);

	/** The groups the window shows, in its order: view, shadows, gi, reflections, foliage, effects, post, textures, antialiasing. */
	static const TArray<FName>& Groups();
	/** A group's words in the window (English; the painter looks them up). */
	static FString GroupName(FName Group);
	/** Low, Medium, High, Epic; anything else is Custom. */
	static FString LevelName(int32 Level);

	/**
	 * 0 to 3; -1 (Custom): the nine groups differ, or one stands over Epic, or one of the two unseen groups was set
	 * otherwise by hand.
	 */
	int32 GetPreset() const;
	/** Every group of the engine to one level, also the two the window does not show (shading, landscape). The resolution scale stays. */
	void SetPreset(int32 Level);
	/** A group's level, 0 to 3 (a level over Epic, which only the console or a hand in the file can set, counts as Epic here). */
	int32 GetGroup(FName Group) const;
	/** A group's level as the engine has it: 4 is Cinematic, which the window does not offer. */
	int32 GetGroupRaw(FName Group) const;
	/** One group. When all nine then stand at one level, the two unseen groups follow, so nine steps make the same as the preset. */
	void SetGroup(FName Group, int32 Level);

	/**
	 * The share of the window's pixels the world is drawn with: 50 to 100, or 0 for the engine's own choice (Automatic),
	 * which is the default and what the game ran at before there were settings. Anything under 50 gives 0.
	 */
	int32 GetResolutionPercent() const;
	void SetResolutionPercent(int32 Percent);

	/** 0 full screen, 1 a window without borders over the whole screen, 2 a window. */
	int32 GetWindowMode() const;
	void SetWindowMode(int32 Mode);
	/** The sizes the window offers (the display's own, largest first, never smaller than 1280 x 720). */
	const TArray<FIntPoint>& GetResolutions();
	FIntPoint GetResolution() const;
	void SetResolution(FIntPoint Size);

	bool GetVSync() const;
	void SetVSync(bool bOn);
	/** Frames a second at most; 0: no cap. The window offers 0, 30, 60, 90, 120, 144. */
	int32 GetFrameCap() const;
	/** The cap as the engine has it (a hand in the settings file can write 59.94). */
	float GetFrameCapExact() const;
	void SetFrameCap(int32 Frames);

	/** Everything back to the defaults (Epic, the automatic resolution scale, no cap, V-sync off; the window's mode and size stay). */
	void ResetToDefaults();

	/** One line for the log and the tests. */
	FString Describe() const;
	/** How many foliage components have a cull distance from here now, and how many follow the density scale. */
	FString DescribeWorld() const;
	/** True for a component of the level's placed foliage (an instanced foliage actor's), in this world. */
	static bool IsFoliage(const UHierarchicalInstancedStaticMeshComponent* Component, const UWorld* World);

	/** True: this run uses what is saved and saves what changes (a person's game, or -BSUserSettings). */
	bool UsesSaved() const { return bSaved; }
	/** True: a change of the window's mode or size is carried out at once (a person's game; a test only writes it down). */
	bool ChangesWindow() const { return bWindow; }

private:
	/** The settings object's quality, V-sync and frame cap into the engine; nothing saved, the world not touched. */
	void PutQuality();
	/** PutQuality, saved (a person's game), and the world's foliage brought to the levels. */
	void ApplyQuality();
	void ApplyWindow();
	void Save();
	void ApplyWorld(UWorld* World);
	void OnPostLoadMap(UWorld* World);
	/** The two groups the window does not show follow the nine when those stand at one level. */
	void FollowPreset();
	/** The level the nine shown groups all stand at, 0 to 3; -1 if they differ or one stands over Epic. */
	int32 NineAgree() const;

	/** A test's first and last act: the two sections of the player's settings file that the engine writes at exit. */
	void KeepFile();
	void GiveFileBack();

	bool bSaved = true;
	bool bWindow = true;
	/** What the settings file held when this run began (a test only): the lines of the quality levels' section and of the settings' own. */
	bool bFileKept = false;
	TArray<FString> KeptQuality;
	TArray<FString> KeptSettings;
	TArray<FIntPoint> Resolutions;
	bool bResolutionsAsked = false;
	/** The window's size before it went to Borderless, to come back to (none yet: zero). */
	FIntPoint ChosenSize = FIntPoint::ZeroValue;
	FDelegateHandle PostLoadHandle;

	/**
	 * What a foliage component had before this touched it, to give back at Epic: X its start cull distance, Y its end
	 * cull distance, Z whether it followed the density scale. Emptied when everything has been given back.
	 */
	TMap<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, FIntVector> Before;
	int32 Culled = 0;
	int32 Thinned = 0;
	int32 Seen = 0;
};
