#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Widgets/SLeafWidget.h"

class UBSUISubsystem;

/**
 * The emote wheel, a layer over the whole picture while X is held: a round plate in the
 * windows' frame style (deep blue, a thread-gold rim, the game's fonts) with one sector for each emote of the wheel,
 * clockwise from 12 o'clock with its name; the sector under the pointer lit and its name in the middle. A click on a
 * sector plays it; every click and the mouse's wheel stay here while it is open. What it shows and which sector is
 * under the pointer are the interface's (UBSUISubsystem, BSUIEmotes.cpp).
 */
class SBSEmoteWheel : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBSEmoteWheel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UBSUISubsystem* InOwner) { Owner = InOwner; }

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/** Only the release of a press made on the wheel, while it is open the same time, is the wheel's: a button held from
	 *  before it opened, or pressed before it last closed, lets go in the game. */
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override { Pressed.Reset(); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return OnMouseButtonDown(MyGeometry, MouseEvent); }
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }

private:
	TWeakObjectPtr<UBSUISubsystem> Owner;
	/** The buttons pressed on the wheel and not yet let go, with the opening of the wheel they were pressed in. */
	TMap<FKey, double> Pressed;
};
