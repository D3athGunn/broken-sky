#pragma once

#include "CoreMinimal.h"
#include "BSUIStyle.h"

struct FBSUIModel;
class UBSUISubsystem;

/**
 * The news of the HUD that must never lie on its frames: the title at the top (a place's, a level's) and the toast's
 * icon. Design points 8 and 13 of 3 Dec 2026: the title was 60 px high in the middle of the screen, over the hero, and
 * a toast with no picture showed an empty square frame. The painters (SBSBanner, SBSToast in SBSHud.cpp), the name
 * plates' keep-clear boxes, the toast's place (UBSUISubsystem::UpdateToastPlace), the state report and the test
 * commands (BSUITitleCheck, BSUIIconCheck) all lay the title out with the one function here, so they cannot drift.
 */

/** The title at the top as it is laid out now, in design pixels. */
struct FBSUIBannerLayout
{
	/** False when no title shows: nothing else is set. */
	bool bShown = false;
	/** How long ago it began, seconds. */
	float Elapsed = 0.f;
	/** The small line's style and the large line's, fitted to the group's width; the large line at its own spacing. */
	FBSUITypeStyle SubType;
	FBSUITypeStyle NameType;
	/** Where each line is drawn (the group's parts) and the rule under them. */
	FBox2f SubRect = FBox2f(ForceInit);
	FBox2f NameRect = FBox2f(ForceInit);
	FBox2f RuleRect = FBox2f(ForceInit);
	/** The small line's words (bSub) and the large line's, at the widest each is ever drawn, 6 px round. */
	bool bSub = false;
	FBox2f SubWords = FBox2f(ForceInit);
	FBox2f NameWords = FBox2f(ForceInit);
	/** The soft plates' outer edges round those words. */
	FBox2f SubPlate = FBox2f(ForceInit);
	FBox2f NamePlate = FBox2f(ForceInit);
	/** The large line's size as drawn (design pixels) and its share of the type's own size. */
	float NameSizePx = 0.f;
	float NameShare = 1.f;
	/** The large line's letter spacing when it has closed up, and when it comes in (thousandths of an em). */
	int32 SettledTracking = 0;
	int32 OpenTracking = 0;
	/** The lines' widths as drawn, and the room their places give them (design pixels). A line still wider than its
	 *  room at the smallest size is cut with an ellipsis, as FBSUIPaint::Text cuts it (bNameCut, bSubCut); FullWidth
	 *  is its width uncut at that size. */
	float NameWidth = 0.f;
	float NameFullWidth = 0.f;
	float NameRoom = 0.f;
	bool bNameCut = false;
	float SubWidth = 0.f;
	float SubFullWidth = 0.f;
	float SubRoom = 0.f;
	bool bSubCut = false;
	/** The name's rows as drawn (in capitals when its type says so): one, or two when it was too wide for its place
	 *  even at BannerSmallestName (BannerTwoRowsLargest). Each row's rectangle; NameRect spans them. */
	TArray<FString> NameRows;
	TArray<FBox2f> NameRowRects;
	/** How far the second row moves the rule down (0 for one row), design pixels. */
	float Drop = 0.f;
};

/** The zone's name on the plate under the minimap, as laid out now, in the minimap group's own design pixels. */
struct FBSUIZoneLayout
{
	/** False when the hero is in no region: no words (the plate still shows). */
	bool bWords = false;
	/** The rows as drawn (one or two, in capitals when the type says so) and each one's rectangle. */
	TArray<FString> Rows;
	TArray<FBox2f> RowRects;
	/** The type, at Share of its own size (1 unless two rows at its size were still too wide). */
	FBSUITypeStyle Type;
	float Share = 1.f;
	/** The plate (grown down by the second row) and the clock's place (moved down with it). */
	FBox2f Plate = FBox2f(ForceInit);
	FBox2f Clock = FBox2f(ForceInit);
	float Drop = 0.f;
	/** The widest row as measured at Share, the room each row has, and whether a row still ends in an ellipsis. */
	float Width = 0.f;
	float Room = 0.f;
	bool bCut = false;
};

/** Lay the zone's name of the minimap out (SBSMinimap paints it, IsSolidAt and BSUIZoneCheck read it). Scale is
 *  design to screen pixels (for measuring). */
void BSUILayZone(const FBSUIStyle& Style, float Scale, const FString& RegionName, FBSUIZoneLayout& Out);

/**
 * The zone's name against its place: a name to lay out, no row cut, the plate and the clock's place (as if the clock
 * showed) clear of the quest tracker and inside the picture. With Expect (a region's name, as in places.json), also the
 * hero in that region and the tracker shown. Each problem is an Error line of the log (BSUIZoneCheck). Returns how many
 * problems.
 */
int32 BSUICheckZone(const UBSUISubsystem& Subsystem, const FString& Expect = FString());

/** Where the title's group stands (its top left) on a picture of Design size, in design pixels. */
FVector2f BSUIBannerMin(const FBSUIStyle& Style, const FVector2f& Design);

/** Lay the title of the model out with its group's top left at Min. Scale is design to screen pixels (for measuring). */
void BSUILayBanner(const FBSUIStyle& Style, float Scale, const FBSUIModel& Model, const FVector2f& Min, FBSUIBannerLayout& Out);

/**
 * Whether a toast's icon is drawn: true when the kit has its picture. A toast with no icon, or with one the kit has
 * no picture of, shows no icon and no frame; it says so once in the log as an Error (a notice slipped through with
 * no picture), once for each title or piece.
 */
bool BSUIToastIconShown(FBSUIStyle& Style, FName Icon, const FString& Title);

/** The piece a portrait's ring shows: the portrait when the kit has its picture, else the settings' PortraitFallback. */
FName BSUIShownPortrait(FBSUIStyle& Style, FName Portrait);

/**
 * The title against what it must not lie on: the player's frame, the party, the target's frame, the minimap, the quest
 * tracker, the toast and the hero on the screen; and inside the picture. Each problem is a line of the log, an Error
 * when bLoud (BSUITitleCheck) and a plain line otherwise (BSUIState). Returns how many problems; -1 when no title shows.
 */
int32 BSUICheckBanner(const UBSUISubsystem& Subsystem, bool bLoud);
