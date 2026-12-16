#pragma once

#include "CoreMinimal.h"

class UBSEmoteComponent;

/** One emote on the wheel: its id (the chat's command, "dance") and the name its sector shows. */
struct FBSEmoteWheelEntry
{
	FName Id;
	FString Name;
};

/**
 * The emote wheel's state (UBSUISubsystem, BSUIEmotes.cpp; drawn by SBSEmoteWheel, SBSHudEmotes.cpp). Open while X is
 * held. Sector 0 is at 12 o'clock and the rest follow clockwise, each the same share of the circle.
 */
struct FBSEmoteWheel
{
	bool bOpen = false;
	double OpenedAt = 0.0;

	/** BSUISettings.EmoteWheel, less what the data has no emote or clip for; built once a hero is there. */
	TArray<FBSEmoteWheelEntry> Entries;
	bool bBuilt = false;

	/** The last choice and how it was made ("click", "release"), for the tests. */
	FName LastChosen;
	FString LastHow;
	/** How many times the wheel closed with nothing chosen. */
	int32 ClosedEmpty = 0;

	/** The hero's emote component whose refusals were shown, and how many: a new one shows its red line. */
	TWeakObjectPtr<UBSEmoteComponent> SeenComponent;
	int32 SeenRefusals = 0;

	/**
	 * The sector at a point FromCentre away from the wheel's middle (design pixels, y down): INDEX_NONE in the middle
	 * (nearer than Inner) and outside the ring (further than Outer).
	 */
	static int32 SectorAt(const FVector2f& FromCentre, float Inner, float Outer, int32 Count)
	{
		const float Distance = FromCentre.Size();
		if (Count <= 0 || Distance < Inner || Distance > Outer)
		{
			return INDEX_NONE;
		}
		// Clockwise from 12 o'clock: up is 0, right a quarter turn.
		float Angle = FMath::Atan2(FromCentre.X, -FromCentre.Y);
		if (Angle < 0.f)
		{
			Angle += 2.f * PI;
		}
		const float Width = 2.f * PI / static_cast<float>(Count);
		return FMath::FloorToInt((Angle + Width * 0.5f) / Width) % Count;
	}

	/** The direction of a sector's middle (0 is up), as a unit vector with y down. */
	static FVector2f SectorDirection(float Angle)
	{
		return FVector2f(FMath::Sin(Angle), -FMath::Cos(Angle));
	}
};

/**
 * The mouse cursor over the world: the sword over a living unit the hero may attack, the gauntlet
 * everywhere else. UBSUISubsystem::UpdateCursor decides it every frame.
 */
struct FBSCursorLook
{
	/** The sword's pictures were looked for (once a level) and found. */
	bool bSwordChecked = false;
	bool bSwordReady = false;

	/** "sword" or "gauntlet", and why (for BSCursorExpect and the log). */
	FName Shown = TEXT("gauntlet");
	FString Why = TEXT("nothing yet");
	/** What the decision wanted, before the pictures were asked (a missing sword still wants "sword"). */
	FName Wanted = TEXT("gauntlet");

	/** Changes of the cursor so far. */
	int32 Changes = 0;
};
