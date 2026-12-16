#pragma once

#include "CoreMinimal.h"
#include "BSUIStyle.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"
#include <atomic>

/**
 * Everything the loading screen draws, made ready on the game thread before it is shown: the kit (a style of its
 * own, with the pieces it uses already loaded), the still, the words and the times. The widget only reads it, so the
 * same look can be drawn by the engine's loading thread while a level loads and by the game's own picture afterwards,
 * and the two are the same picture: every animation runs on the clock (FPlatformTime::Seconds), not on a tick.
 * It is changed only on the game thread, and never while a level is loading.
 */
struct FBSLoadingLook
{
	TSharedPtr<FBSUIStyle> Style;

	/** The still (a texture kept alive by the loading subsystem); none: the cloth alone. */
	FSlateBrush Still;
	bool bHasStill = false;
	FVector2f StillSize = FVector2f(1920.f, 1080.f);

	/** The small gold line over the words (who says it, where it is written) and the words. */
	FString Label;
	FString Line;
	/** Counts up when the words change: the widget wraps them once. */
	int32 Serial = 0;

	/**
	 * Where the screen takes the hero, as the place's banner names it: the place and its region (empty: the screen names
	 * nowhere, as at the game's start and while a level loads). Named on the game thread once the hero stands there,
	 * behind the screen; PlaceFrom is the clock's time at which the name began to come.
	 */
	FString Place;
	FString Region;
	double PlaceFrom = -1.0;
	float PlaceFadeSeconds = 0.5f;
	/** Design pixels between the name's foot and the plate's top. */
	float PlaceGap = 12.f;

	/**
	 * The logo: up to three of the kit's pieces in the order they are tried (UBSUISettings::GetLogoOrder), each with its
	 * file's shape and where it stands: the expansion's in the top left corner, LogoWidth wide and LogoInset in from the
	 * edges (design pixels), clear of the still's middle; the old wordmark (logo_title) where the title has it. LogoPick
	 * is the one drawn, checked on the game thread each time the screen comes; below zero none can be drawn and the
	 * title's name is written in letters where the title has it. Made once, before the screen is first drawn.
	 */
	static constexpr int32 MaxLogos = 3;
	FName LogoPieces[MaxLogos];
	FVector2f LogoSizes[MaxLogos];
	bool bLogoCorner[MaxLogos] = { false, false, false };
	int32 NumLogos = 0;
	std::atomic<int32> LogoPick{ -1 };
	float LogoWidth = 365.f;
	float LogoInset = 42.f;

	/**
	 * The clock's time at which the screen began to come, and at which it began to go (below zero: it stays). Atomic: the
	 * game thread may set them while the engine's loading thread still draws (a level loaded under a screen that was lifting).
	 */
	std::atomic<double> FadeInStart{ 0.0 };
	float FadeInSeconds = 0.35f;
	/** A screen that goes dark first (fast travel): the cloth alone comes over this long, then the rest over FadeInSeconds.
	 *  Zero (every other screen): all of it comes together. */
	std::atomic<float> DarkSeconds{ 0.f };   // read by the engine's loading thread too, as the times beside it
	std::atomic<double> FadeOutStart{ -1.0 };
	float FadeOutSeconds = 0.7f;

	/**
	 * The bar under the plate, 0 to 1 (BarAt). The game thread sets BarFloor from the measures of "ready" (it only grows);
	 * while a level loads (LoadFrom at or above zero) the bar goes on the clock towards LoadShare, so that it moves on the
	 * engine's loading thread too, where nothing says how far the load is.
	 */
	bool bBar = true;
	std::atomic<double> LoadFrom{ -1.0 };
	std::atomic<float> BarFloor{ 0.f };
	float LoadShare = 0.6f;
	float LoadSeconds = 45.f;

	// The interface's scale rule (UBSUISettings and the player's own scale), so the logo stands where the title's does.
	FVector2f ReferenceSize = FVector2f(1920.f, 1080.f);
	float MinScale = 0.8f;
	float MaxScale = 2.5f;
	float Boost = 1.15f;
	FVector2f MinSheetSize = FVector2f(1600.f, 900.f);

	FVector2f PlateSize = FVector2f(940.f, 148.f);
	float PlateFromFoot = 84.f;
	float StillBrightness = 0.9f;
	float StillDrift = 0.04f;
	float StillDriftSeconds = 24.f;
	float ThreadDrawSeconds = 2.6f;
	float ThreadRestSeconds = 0.5f;
	float ThreadFadeSeconds = 0.7f;
	/** The rule and the plate's edge can be drawn as their pictures (a texture with its resource made, checked on the game thread each time the screen comes); else their plain stand-ins are drawn. */
	bool bRulePiece = false;
	bool bPlatePiece = false;

	/** How often it was drawn by the engine's loading thread (while a level loaded) and by the game's picture. */
	std::atomic<int32> MoviePaints{ 0 };
	std::atomic<int32> GamePaints{ 0 };

	/**
	 * The bar as it was drawn under this screen: how often, where first and last (0 to 1; below zero: never), how often
	 * farther than at the paint before and how often less far, and how often farther between two paints of the engine's
	 * loading thread (while a level loads and the game's own thread stands). The proof that the bar moves is two paints
	 * (the reviewer's read of 22 Nov 2026: one sample above zero passed a bar that stood still).
	 */
	std::atomic<int32> BarPaints{ 0 };
	std::atomic<int32> BarRises{ 0 };
	std::atomic<int32> BarFalls{ 0 };
	std::atomic<int32> BarMovieRises{ 0 };
	std::atomic<float> BarFirst{ -1.f };
	std::atomic<float> BarLast{ -1.f };
	void NoteBar(float Value, bool bByLoadingThread);
	void ResetBarCount();

	/** 0 gone, 1 whole: the cloth under everything. */
	float AlphaAt(double Now) const;
	/** The same for everything over the cloth (the still, the words, the logo): later than the cloth after DarkSeconds. */
	float ArtAlphaAt(double Now) const;
	/** How long the screen takes to come whole. */
	float ComeSeconds() const { return FadeInSeconds + DarkSeconds.load(); }

	/** The bar, 0 to 1. */
	float BarAt(double Now) const;
};

/**
 * The loading screen: the game's logo as the title has it, a still of the game, one line of the world's own words on
 * a cloth plate, the gold thread drawing itself round the plate's edge, and over the plate the name of the place the
 * hero is taken to. One leaf over the whole picture. It is made twice from one look: once for the engine's movie
 * player (the loading thread draws it while a level loads; that one takes every key and click) and once on the game's
 * picture (until the world is ready to be seen). On the game's picture the subsystem's guard takes every key and click
 * while the screen is up and the widget itself lets the pointer through, so that a click in its fade-out reaches the
 * title under it (22 Nov 2026: in a packaged game a press 0.3 s into the fade landed on the screen and was lost).
 */
class SBSLoadingScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBSLoadingScreen) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<FBSLoadingLook, ESPMode::ThreadSafe>& InLook, bool bInMovie);

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(64.0, 64.0); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	// A button or a key let go goes on to the game under the screen, so that nothing stays held there.
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Unhandled(); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override { return FReply::Handled(); }
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override { return FReply::Unhandled(); }
	virtual FReply OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent) override { return FReply::Handled(); }

	/** The plate's rectangle on a picture of this size, in design pixels, for so many rows of words. */
	static FBox2f PlateRect(const FBSLoadingLook& Look, const FVector2f& Screen, int32 Rows);

	/** The scale from design pixels to real pixels on a picture of this size, by the interface's rule. */
	static float ScaleFor(const FBSLoadingLook& Look, const FVector2f& Pixels);

private:
	TSharedPtr<FBSLoadingLook, ESPMode::ThreadSafe> Look;
	bool bMovie = false;

	// Kept between paints: the still's brush with its window onto the picture, and the words in rows.
	mutable FSlateBrush DrawBrush;
	mutable int32 WrappedSerial = -1;
	mutable float WrappedScale = 0.f;
	mutable float WrappedWidth = 0.f;
	mutable TArray<FString> Rows;
};
