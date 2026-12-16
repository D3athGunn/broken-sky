#pragma once

#include "CoreMinimal.h"
#include "BSUIPressMark.h"
#include "SBSHud.h"
#include "Widgets/SLeafWidget.h"

class UBSUISubsystem;

/** A press that this widget of the HUD's canvas does not want goes to what lies under it there, as if this widget were not:
 *  Slate itself asks the widget's parents next, never the ones beside it. bSlateDouble: it came as Slate's own double click,
 *  and goes on as one (FBSMouseWatch hands nearly every one on as an ordinary press, FBSMouseWatch::IsDoubleClick). */
FReply BSUIPressUnder(const SWidget& Over, const FPointerEvent& MouseEvent, bool bSlateDouble = false);

/**
 * The menu of a right click on a player (UBSUIGroupPanel has what it says and does): a small plate at the pointer with his
 * name and the rows, over the whole interface while it is open. The left button picks a row. A press beside it closes it,
 * and one of the right button goes on to what is there: another player's frame, a window, or the world (the camera turns).
 */
class SBSGroupMenu : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBSGroupMenu) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UBSUISubsystem* InOwner) { Owner = InOwner; }

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return Press(MyGeometry, MouseEvent, false); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return Press(MyGeometry, MouseEvent, true); }

private:
	FReply Press(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bSlateDouble);
	TWeakObjectPtr<UBSUISubsystem> Owner;
	/** Where the last paint drew the plate and its rows, in the layer's own pixels. */
	mutable FBox2f Plate = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
	mutable TArray<FBox2f> Rows;
	mutable int32 PaintedSerial = 0;
};

/** The window in the middle: who invites the player, or asks to be let into his group, with Accept and Decline. */
class SBSGroupAsk : public SBSHudPart
{
	BS_HUD_PART(SBSGroupAsk)
public:
	/** A click on the window as it was last drawn never goes through to the world, also when its question has just gone
	 *  (UBSUIGroupPanel::HoldsAsk). The second press of a double click answers nothing: the next question may stand there. */
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return Press(MyGeometry, MouseEvent, false); }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return Press(MyGeometry, MouseEvent, true); }
	/** (The world heard no press, so a release is nothing to it; and one of a button that went down on the world is its own.) */
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Unhandled(); }
protected:
	virtual bool WantsPaint(const FBSUIModel& Model) const override;
	virtual void PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const override;
	virtual bool IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const override;
	virtual void OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent) override;

private:
	FReply Press(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bSlateDouble);
	/** On the window as the last picture has it, or had it until a moment ago. */
	bool IsOnFrame(const FVector2f& Local) const;
	mutable float Rise = 0.f;        // (it comes up a little from below as it opens)
	mutable bool bInPicture = false;
	/** When the window took the last press: a double click's second one is then nobody's, whatever stands there by now. */
	FBSUIPressMark TookPress;

	mutable FBox2f Frame = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
	mutable FBox2f Buttons[2] = { FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector), FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector) };
	/** Which question shows, and since when: a click meant for the one before it is not the next one's answer. */
	mutable int32 ShownNumber = 0;
	mutable double ShownAt = 0.0;
};
