// The skills window (key P) and the action bar's mouse. The layout they change is
// BSUIActionBar.cpp's.
//
// The bar: a click uses a place when the left button is let go over the place it went down on, so that a drag
// never fires a skill. Pressed and moved more than BarDragPixels, the place is dragged instead: let go on another
// place, the two swap (or it moves to an empty one); let go on nothing, the place is cleared. Nothing is dragged
// while a cast runs.

#include "SBSHud.h"
#include "BSText.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
	bool SkillsInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}

	float SkillsDragPixels()
	{
		return FMath::Max(UBSUISettings::Get()->BarDragPixels, 1.f);
	}

	/** The rows start under the header's rule; each is 64 design pixels, 24 in from the window's sides (440 wide). */
	const float SkillsRowTop = 70.f;
	const float SkillsRowPitch = 64.f;
	const float SkillsRowLeft = 24.f;
	const float SkillsRowRight = 416.f;
}

// ---------------------------------------------------------------------------------------------- the action bar's mouse

int32 SBSActionBar::PlaceAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const int32 Count = Subsystem ? FMath::Min(Group.RepeatCount, Subsystem->GetModel().Slots.Num()) : 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (SkillsInBox(SlotRect(Group, Index), Local))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FReply SBSActionBar::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !WantsPaint(Subsystem->GetModel()))
	{
		return FReply::Unhandled();
	}
	const FBSUIGroup& Group = Subsystem->GetStyle().Group(GroupName);
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if (!IsSolidAt(Group, Local))
	{
		return FReply::Unhandled();
	}
	const int32 Place = MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? PlaceAt(Group, Local) : INDEX_NONE;
	if (Place != INDEX_NONE)
	{
		// Nothing is used yet: the release decides between a click and a drag.
		PressedPlace = Place;
		PressedLocal = Local;
		bDragging = false;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	// A click on the bar never reaches the world.
	return FReply::Handled();
}

FReply SBSActionBar::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || PressedPlace == INDEX_NONE)
	{
		return FReply::Unhandled();
	}
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if (!bDragging && FVector2f::Distance(Local, PressedLocal) > SkillsDragPixels())
	{
		// A drag from here on, even when it is refused (an empty place, a cast running): the release uses nothing.
		bDragging = true;
		Subsystem->BeginBarDrag(PressedPlace);
	}
	if (bDragging)
	{
		Subsystem->MoveBarDrag(FVector2f(MouseEvent.GetScreenSpacePosition()));
	}
	return FReply::Handled();
}

FReply SBSActionBar::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || PressedPlace == INDEX_NONE || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return SBSHudPart::OnMouseButtonUp(MyGeometry, MouseEvent);
	}
	const FBSUIGroup& Group = Subsystem->GetStyle().Group(GroupName);
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const int32 From = PressedPlace;
	const bool bWasDrag = bDragging;
	PressedPlace = INDEX_NONE;
	bDragging = false;
	if (bWasDrag)
	{
		if (Subsystem->GetModel().BarDragFrom == From)
		{
			Subsystem->EndBarDrag(FVector2f(MouseEvent.GetScreenSpacePosition()));
		}
	}
	else if (PlaceAt(Group, Local) == From)
	{
		// A click: the place is used on the release.
		Subsystem->PressSlot(From, false);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SBSActionBar::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	SBSHudPart::OnMouseCaptureLost(CaptureLostEvent);
	if (PressedPlace != INDEX_NONE)
	{
		PressedPlace = INDEX_NONE;
		bDragging = false;
		if (UBSUISubsystem* Subsystem = Owner.Get())
		{
			Subsystem->CancelBarDrag();
		}
	}
}

// ---------------------------------------------------------------------------------------------- the skills window

FBox2f SBSSkillsWindow::RowRect(int32 Row)
{
	const float Top = SkillsRowTop + SkillsRowPitch * static_cast<float>(Row);
	return FBox2f(FVector2f(SkillsRowLeft, Top), FVector2f(SkillsRowRight, Top + SkillsRowPitch - 6.f));
}

FBox2f SBSSkillsWindow::IconRect(int32 Row)
{
	const FBox2f Rect = RowRect(Row);
	const float Size = 48.f;
	const FVector2f Min(Rect.Min.X + 6.f, Rect.GetCenter().Y - Size * 0.5f);
	return FBox2f(Min, Min + FVector2f(Size, Size));
}

int32 SBSSkillsWindow::ShownRows(const FBSUIGroup& Group, int32 Count)
{
	int32 Shown = 0;
	while (Shown < Count && RowRect(Shown).Max.Y <= Group.Size.Y - 40.f)
	{
		++Shown;
	}
	return Shown;
}

int32 SBSSkillsWindow::RowAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const int32 Count = Subsystem ? ShownRows(Group, Subsystem->GetModel().SkillRows.Num()) : 0;
	for (int32 Row = 0; Row < Count; ++Row)
	{
		if (SkillsInBox(RowRect(Row), Local))
		{
			return Row;
		}
	}
	return INDEX_NONE;
}

bool SBSSkillsWindow::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return SkillsInBox(FBox2f(FVector2f::ZeroVector, Group.Size), Local);
}

void SBSSkillsWindow::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem)
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;

	// It comes up in a sixth of a second, as the other windows do: fading in, rising twelve pixels.
	const float Opening = FMath::Clamp(static_cast<float>(Model.Now - Model.SkillsChanged) / 0.16f, 0.f, 1.f);
	const float Inverse = 1.f - Opening;
	Paint.Alpha *= Opening;
	Paint.Origin = FVector2f(0.f, 12.f * Inverse * Inverse * Inverse);

	const FBox2f Frame(FVector2f::ZeroVector, Group.Size);
	BSUIPaintWindowFrame(Paint, Frame, BSLOC("Skills"), Pointer);

	const FBSUITypeStyle& NameType = Style.Type(TEXT("body.bold"));
	const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
	const int32 Hovered = bDragging ? INDEX_NONE : RowAt(Group, Pointer);
	const int32 Shown = ShownRows(Group, Model.SkillRows.Num());
	if (Shown < Model.SkillRows.Num())
	{
		// Never silently: a class with more skills than the window's rows is said in the log once a window.
		static int32 SaidFor = INDEX_NONE;
		if (SaidFor != Model.SkillRows.Num())
		{
			SaidFor = Model.SkillRows.Num();
			UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the skills window shows %d of %d skills: its group (win.skills) is too short for the rest"), Shown, Model.SkillRows.Num());
		}
	}
	for (int32 Row = 0; Row < Shown; ++Row)
	{
		const FBSUISkillRow& Skill = Model.SkillRows[Row];
		const FBox2f Rect = RowRect(Row);
		if (Row == Hovered)
		{
			Paint.Fill(Rect, Style.Color(TEXT("thread.400"), 0.08f));
		}
		const FBox2f Icon = IconRect(Row);
		Paint.Piece(TEXT("slot_normal"), Icon);
		const float Held = (bDragging && Row == PressedRow) ? 0.35f : 1.f;
		Paint.Piece(Skill.Icon, Icon.ExpandBy(-3.f), Skill.bKnown ? FLinearColor(1.f, 1.f, 1.f, Held) : FLinearColor(0.3f, 0.3f, 0.32f, 1.f));
		if (!Skill.bKnown)
		{
			const FVector2f Half(12.f, 12.f);
			Paint.Piece(TEXT("icon_lock"), FBox2f(Icon.GetCenter() - Half, Icon.GetCenter() + Half));
		}
		Paint.Piece(Row == Hovered ? TEXT("slot_line_hover") : TEXT("slot_line"), Icon);

		const float TextLeft = Icon.Max.X + 14.f;
		Paint.Text(Skill.Name, NameType, FBox2f(FVector2f(TextLeft, Rect.Min.Y + 6.f), FVector2f(Rect.Max.X - 6.f, Rect.Min.Y + 30.f)),
			Style.Color(Skill.bKnown ? TEXT("ivory") : TEXT("ivory.dim")), EBSUIAlign::Left);
		const FString Line = Skill.bKnown ? FString(BSLOC("Learned"))
			: BSFMT("Level {Level}, at your class trainer", { TEXT("Level"), Skill.Level });
		Paint.Text(Line, Small, FBox2f(FVector2f(TextLeft, Rect.Min.Y + 30.f), FVector2f(Rect.Max.X - 6.f, Rect.Min.Y + 50.f)),
			Style.Color(Skill.bKnown ? TEXT("ok") : TEXT("ivory.faint")), EBSUIAlign::Left);

		FBSUITooltip Tip;
		if (Row == Hovered && Subsystem->BuildSkillTooltip(Skill.SkillId, Tip))
		{
			// Beside the window, level with the row: it hides none of the list.
			Tip.Side = 2;
			Tip.Anchor = Paint.ToAbsolute(FBox2f(FVector2f(0.f, Rect.Min.Y), FVector2f(Group.Size.X, Rect.Max.Y)));
			Subsystem->OfferTooltip(Tip);
		}
	}
	Paint.Text(BSLOC("Drag a learned skill onto the action bar."), Small, FBox2f(FVector2f(SkillsRowLeft, Group.Size.Y - 34.f), FVector2f(SkillsRowRight, Group.Size.Y - 14.f)),
		Style.Color(TEXT("ivory.soft")), EBSUIAlign::Left);

	// The skill being dragged follows the pointer, as a thing from the bag does.
	if (bDragging && Model.SkillRows.IsValidIndex(PressedRow))
	{
		const FVector2f Half(20.f, 20.f);
		Paint.Origin = FVector2f::ZeroVector;
		Paint.Piece(Model.SkillRows[PressedRow].Icon, FBox2f(Pointer - Half, Pointer + Half));
	}
}

FReply SBSSkillsWindow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem)
	{
		return FReply::Unhandled();
	}
	const FBSUIGroup& Group = Subsystem->GetStyle().Group(GroupName);
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if (!IsSolidAt(Group, Local))
	{
		return FReply::Unhandled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	if (SkillsInBox(BSUIWindowCloseButton(FBox2f(FVector2f::ZeroVector, Group.Size)), Local))
	{
		Subsystem->SetWindowOpen(TEXT("skills"), false);
		return FReply::Handled();
	}
	const int32 Row = RowAt(Group, Local);
	const TArray<FBSUISkillRow>& Rows = Subsystem->GetModel().SkillRows;
	if (Rows.IsValidIndex(Row) && Rows[Row].bKnown)
	{
		// Picked up only once it moves; a plain click does nothing.
		PressedRow = Row;
		PressedLocal = Local;
		bDragging = false;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Handled();
}

FReply SBSSkillsWindow::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (PressedRow == INDEX_NONE)
	{
		return FReply::Unhandled();
	}
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if (!bDragging && FVector2f::Distance(Local, PressedLocal) > SkillsDragPixels())
	{
		bDragging = true;
	}
	return FReply::Handled();
}

FReply SBSSkillsWindow::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || PressedRow == INDEX_NONE || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return SBSHudPart::OnMouseButtonUp(MyGeometry, MouseEvent);
	}
	const int32 Row = PressedRow;
	const bool bWasDrag = bDragging;
	PressedRow = INDEX_NONE;
	bDragging = false;
	const TArray<FBSUISkillRow>& Rows = Subsystem->GetModel().SkillRows;
	if (bWasDrag && Rows.IsValidIndex(Row))
	{
		// Let go on a place of the bar: the skill goes there (what was there goes away; the bar shows a skill twice
		// if the player wants it twice).
		const int32 Place = Subsystem->BarPlaceAtAbsolute(FVector2f(MouseEvent.GetScreenSpacePosition()));
		if (Place != INDEX_NONE)
		{
			Subsystem->PutSkillOnBar(Rows[Row].SkillId, Place);
		}
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SBSSkillsWindow::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	SBSHudPart::OnMouseCaptureLost(CaptureLostEvent);
	PressedRow = INDEX_NONE;
	bDragging = false;
}
