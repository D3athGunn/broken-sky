#pragma once

// The icons over the world (task icons-001; 14 Dec 2026): a quest's mark, a trader's or a trainer's sign, over a
// person, an animal or a thing. Two rules, the same for every one of them:
//  - it stands over the middle of what it belongs to, its lower edge one small height over the top of it, and does not
//    follow an animation (FBSBodyStance): it neither bobs nor drifts;
//  - it comes at one distance and goes at another (UBSUISettings::WorldIconShowDistance, WorldIconHideDistance), and
//    nothing else takes it away (a window or a panel of the interface is drawn over it, like over the world). A landing
//    ring has a pair of its own: whoever glides to it must see it from 400 m.
//  Until then an icon was a part of the name plate and went with it: behind an awning, over the hero's own body, under
//  another name, and when sixty others stood nearer.
// The name is over the icon and keeps the names' own rules (SBSHudPlates.cpp).
//
// Here too: the colour of each quest of the log (the maps, the list on the right), and the measure of all this: where each
// icon is drawn on every frame, against the body it belongs to (BSUIIconWatch), and whether the minimap shows where each
// open quest wants the hero to go (BSUIGoalCheck).

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSUIIcons.generated.h"

class APlayerController;
class FBSUIProjector;
class FBSUIPaint;
class UBSUISettings;
struct FBSUIModel;
struct FBSUIPlate;
struct FBSNameplateInfo;

/** An icon over the world, kept from frame to frame. */
struct FBSUIWorldIcon
{
	TWeakObjectPtr<AActor> Actor;
	/** The kit's piece. */
	FName Piece;
	/** A service's sign (a trader, a trainer, the guild book): smaller, with no glow; bBright: at full brightness. */
	bool bService = false;
	bool bBright = false;
	/** Over the middle of what it belongs to, on its top. */
	FVector Top = FVector::ZeroVector;
	/** From the hero, in centimetres. */
	float Distance = 0.f;
	/** Within the distance it shows at; and how much of it is there now (it comes and goes over WorldIconFadeSeconds). */
	bool bOn = false;
	float Shown = 0.f;
	double Seen = -1000.0;

	// On this frame, in design pixels.
	bool bInPicture = false;
	FVector2f Centre = FVector2f::ZeroVector;
	float Size = 0.f;
	float Depth = 0.f;

	FBox2f Box() const { return FBox2f(Centre - FVector2f(Size, Size) * 0.5f, Centre + FVector2f(Size, Size) * 0.5f); }
};

UCLASS()
class BROKENSKY_API UBSUIIconSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSUIIconSubsystem* Get(const UObject* WorldContext);

	// ---- the icons over the world
	/** How far from the hero the icon over this unit comes (X) and goes (Y), in centimetres. */
	static FVector2f RangeOf(const FBSNameplateInfo& Info, const UBSUISettings& Settings);
	/** Once a frame, when the plates have their places: which icons there are, where they stand, and which of them show. */
	void Follow(const TArray<FBSUIPlate>& Plates, const UBSUISettings& Settings, double Now);
	/** Once a painted frame, before the names are laid out: where each is in the picture. */
	void LayOut(const FBSUIModel& Model, const UBSUISettings& Settings, const APlayerController& Controller, const FBSUIProjector& Project, float PixelsToLocal);
	/** The icon of a plate's unit (FBSUIPlate::Key) while any of it shows; null for none. */
	const FBSUIWorldIcon* Find(uint32 Key) const;
	/** Those in the picture now, the far ones first: the order they are painted in and, read from the end, clicked in. */
	void InOrder(TArray<TPair<uint32, const FBSUIWorldIcon*>>& Out) const;
	/** Over the names, in the order InOrder gave. */
	void Paint(FBSUIPaint& Paint, const FBSUIModel& Model, const UBSUISettings& Settings, TConstArrayView<TPair<uint32, const FBSUIWorldIcon*>> Order);

	// ---- the quests' colours
	/** The quests of the log in the order they were taken: each keeps its colour while it is in the log, and a new one takes
	 *  the first colour nobody has. */
	void SetQuests(TConstArrayView<FName> InLog);
	/** The colour of a quest of the log: its marks on the minimap and the map, and its title in the list on the right. Gold
	 *  for any other. */
	FLinearColor QuestColour(FName Quest) const;
	static FLinearColor ColourAt(int32 Slot);

	/** The marks on the minimap's rim, round it, as they were laid out last (their keys; FBSUIMapSigns::LayMinimap). */
	TArray<FName> RimOrder;

	// ---- the measure
	/** For so many seconds every painted frame writes a row for each icon to Saved/Icons/<Name>.csv. */
	void StartWatch(float Seconds, const FString& Name);
	bool IsWatching() const { return WatchEnd > 0.0; }
	/** The frame is painted: its rows. */
	void NoteFrame(const FBSUIModel& Model, const APlayerController& Controller, float PixelsToLocal);

private:
	TMap<uint32, FBSUIWorldIcon> Icons;
	TMap<FName, int32> QuestSlots;
	double FollowedAt = -1.0;

	double WatchEnd = 0.0;
	double WatchFrom = 0.0;
	double WatchLast = -1.0;
	int32 WatchFrame = 0;
	FString WatchName;
	FString Rows;
};
