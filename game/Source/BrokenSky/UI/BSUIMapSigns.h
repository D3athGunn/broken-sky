#pragma once

// The signs of the minimap and the map.
//
// Every sign is drawn from its own outlines, not from a small picture: its edges are smooth at any size and on any screen.
// A quest's signs are in the quest's own colour (UBSUIIconSubsystem::QuestColour), so that two quests never look alike.
// What the hero is after never leaves the minimap: when its place is farther than the minimap shows, its sign stands on
// the rim in the place's direction, with a small point outwards.

#include "CoreMinimal.h"

class FBSUIPaint;
class UBSUISubsystem;
struct FBSUIMapMark;

/** A ground to hunt or gather in, in the colour of its quest: BSUIPaintMapArea (SBSHud.h) with a colour. */
void BSUIPaintMapGround(FBSUIPaint& Paint, const FLinearColor& Colour, const FVector2f& At, float Radius, const FVector2f& ClipCentre, float ClipRadius, const FBox2f* ClipRect, float Tall);

/** One mark on the minimap as it is drawn now. */
struct FBSUIMinimapSign
{
	/** Its place in the model's marks; none only for a chosen quest's place (bGuide) whose mark is not there yet. */
	int32 Mark = INDEX_NONE;
	/** From the minimap's middle, design pixels. */
	FVector2f At = FVector2f::ZeroVector;
	/** A share of the sign's full size. */
	float Size = 1.f;
	/** Its place is farther than the minimap shows: the sign is on the rim, and Way is the place's own direction (a sign that
	 *  has made room for another stands a little beside it, and its point still shows the way). */
	bool bRim = false;
	FVector2f Way = FVector2f::ZeroVector;
	/** The chosen quest's place: on the rim the route's arrow, in the disc the sign in a ring. Always the last. */
	bool bGuide = false;
};

struct FBSUIMapSigns
{
	/** On the rim a sign is this much of its size. */
	static constexpr float RimSize = 0.85f;
	/** How near the pointer must be to a sign's middle on the big map, design pixels: for its note and for a click alike. */
	static constexpr float MapReach = 21.f;

	/** How far from the minimap's middle a sign may stand in a direction: inside the ring, and over the zone's name. */
	static float RimReach(float Radius, const FVector2f& Way);
	/**
	 * Keeps a place on the minimap: a place farther than the rim comes to the rim in its own direction (true), one inside
	 * stays where it is. Offset is from the minimap's middle, design pixels. For every mark that must never leave it: the
	 * quests', and a group's members' (with Member, below).
	 */
	static bool HoldOnRim(FVector2f& Offset, float Radius);

	/** On the rim: two signs stand this far apart (degrees) where their places lie in nearly one direction, and none farther
	 *  than that from its own place's direction, however many they are. */
	static constexpr float RimApart = 14.f;
	static constexpr float RimAside = 30.f;
	/** Two places whose directions pass each other change sides only when they are this far past (degrees): a hero who walks
	 *  towards a far village does not make its signs change places at every step. */
	static constexpr float RimHold = 4.f;

	/** Everything the minimap shows of the model's marks now, in the order it is drawn: the painter, a click and the checks
	 *  all go by this one list. */
	static void LayMinimap(const UBSUISubsystem& UI, TArray<FBSUIMinimapSign>& Out);

	/** Half of a sign's height at full size, design pixels: the room a name on the map keeps, and how near a click must be. */
	static float HalfOf(const FBSUIMapMark& Mark);

	/** Is a point, seen from a sign's middle, on the sign itself? */
	static bool Covers(const FBSUIMapMark& Mark, const FVector2f& From, float Size);

	/** A mark's sign centred at a point. */
	static void Paint(FBSUIPaint& Paint, const FBSUIMapMark& Mark, const FVector2f& At, float Size, float Fade = 1.f);
	/** The small point beside a sign on the rim. Way: where it points, from the sign. */
	static void PaintRimPoint(FBSUIPaint& Paint, const FVector2f& At, const FVector2f& Way, float Half, const FLinearColor& Colour, float Fade = 1.f);
	/** Where a sign on the rim points: to the ring's edge in its place's own direction. */
	static FVector2f RimPointWay(const FBSUIMinimapSign& Sign, float Radius);
	/** The player's arrow in its ring. Yaw 0 looks east. */
	static void PaintHero(FBSUIPaint& Paint, const FVector2f& At, float Yaw, float Radius);
	/** Another player of the hero's group: a disc in a colour with a light rim. */
	static void PaintMember(FBSUIPaint& Paint, const FVector2f& At, float Radius, const FLinearColor& Colour, float Fade = 1.f);
	/** A tick: what is done. */
	static void PaintTick(FBSUIPaint& Paint, const FVector2f& At, float Half, const FLinearColor& Colour);
};
