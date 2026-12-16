// The two widgets of a group of real players (SBSHudGroup.h): the menu of a right click on a player, and the window in the
// middle of the screen with Accept and Decline. What they say and do is UBSUIGroupPanel's.

#include "SBSHudGroup.h"
#include "BSMouseWatch.h"
#include "BSText.h"
#include "BSUIGroupPanel.h"
#include "BSUINews.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"
#include "Layout/ArrangedChildren.h"

namespace
{
	constexpr float MenuPad = 12.f;
	constexpr float MenuRow = 32.f;
	/** So long after a question has come up its buttons take no click. */
	constexpr double AskGuardSeconds = 0.35;
	/** A double click's second press comes within this of the first: the machine's own time for it. */
	double SecondPressSeconds() { return FBSUIPressMark::DoubleClickSeconds(); }
	/** So far it rises while it opens. */
	constexpr float AskRise = 12.f;

	bool GroupInBox(const FBox2f& Box, const FVector2f& Point)
	{
		return Point.X >= Box.Min.X && Point.X <= Box.Max.X && Point.Y >= Box.Min.Y && Point.Y <= Box.Max.Y;
	}
}

// -------------------------------------------------------------------------------------------------------- the menu

int32 SBSGroupMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	UBSUISubsystem* Subsystem = Owner.Get();
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(Subsystem);
	Rows.Reset();
	if (Panel)
	{
		Panel->DrawnRows.Reset();
	}
	if (!Subsystem || !Panel || !Panel->IsMenuOpen() || !Subsystem->GetStyle().IsLoaded())
	{
		return LayerId;
	}
	const FBSUIGroupMenu& Menu = Panel->GetMenu();
	PaintedSerial = Menu.Serial;
	FBSUIStyle& Style = Subsystem->GetStyle();
	FBSUIPaint Paint(Style, AllottedGeometry, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A);
	Paint.Alpha *= FMath::Clamp(static_cast<float>(Subsystem->GetModel().Now - Menu.OpenedAt) / 0.08f, 0.f, 1.f);

	const FBSUITypeStyle& NameType = Style.Type(TEXT("body.bold"));
	const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
	const FBSUITypeStyle& RowType = Style.Type(TEXT("body"));
	float Width = FMath::Max3(168.f, Paint.Measure(Menu.Name, NameType.Font), Paint.Measure(Menu.About, Small.Font));
	for (const FBSUIGroupRow& Row : Menu.Rows)
	{
		Width = FMath::Max(Width, Paint.Measure(Row.Text, RowType.Font) + 12.f);
	}
	Width += 2.f * MenuPad;
	const float Head = MenuPad + NameType.LinePx + Small.LinePx + 8.f;
	const FVector2f Size(Width, Head + MenuRow * static_cast<float>(Menu.Rows.Num()) + 8.f);
	// At the pointer, whole inside the picture.
	const FVector2f Picture(AllottedGeometry.GetLocalSize());
	const FGeometry& Desk = GetTickSpaceGeometry();
	FVector2f At = FVector2f(Desk.AbsoluteToLocal(FVector2D(Menu.Absolute))) + FVector2f(4.f, 4.f);
	At.X = FMath::Clamp(At.X, 8.f, FMath::Max(Picture.X - Size.X - 8.f, 8.f));
	At.Y = FMath::Clamp(At.Y, 8.f, FMath::Max(Picture.Y - Size.Y - 8.f, 8.f));
	Plate = FBox2f(At, At + Size);
	Paint.Piece(TEXT("plate_tooltip"), Plate);

	const float Left = At.X + MenuPad;
	const float Right = Plate.Max.X - MenuPad;
	float Y = At.Y + MenuPad - 2.f;
	Paint.Text(FBSText::Raw(Menu.Name), NameType, FBox2f(FVector2f(Left, Y), FVector2f(Right, Y + NameType.LinePx)), Style.Color(TEXT("who.player")));
	Y += NameType.LinePx;
	Paint.Text(Menu.About, Small, FBox2f(FVector2f(Left, Y), FVector2f(Right, Y + Small.LinePx)), Style.Color(TEXT("ivory.dim")));
	Y = At.Y + Head;
	const FVector2f Pointer(Desk.AbsoluteToLocal(FVector2D(Subsystem->GetPointerAbsolute())));
	for (const FBSUIGroupRow& Row : Menu.Rows)
	{
		const FBox2f Box(FVector2f(At.X + 6.f, Y), FVector2f(Plate.Max.X - 6.f, Y + MenuRow));
		const bool bAsks = Row.Act != EBSUIGroupAct::None;
		if (bAsks && GroupInBox(Box, Pointer))
		{
			Paint.Piece(TEXT("plate_row_hover"), Box);
		}
		Paint.Text(Row.Text, RowType, FBox2f(FVector2f(Left, Y + (MenuRow - RowType.LinePx) * 0.5f), FVector2f(Right, Y + MenuRow)), Style.Color(bAsks ? TEXT("ivory") : TEXT("ivory.dim")));
		Rows.Add(Box);
		Panel->DrawnRows.Add(FBox2f(FVector2f(Desk.LocalToAbsolute(Box.Min)), FVector2f(Desk.LocalToAbsolute(Box.Max))));
		Y += MenuRow;
	}
	return LayerId + 2;
}

FReply BSUIPressUnder(const SWidget& Over, const FPointerEvent& MouseEvent, bool bSlateDouble)
{
	const TSharedPtr<SWidget> Canvas = Over.GetParentWidget();
	if (!Canvas.IsValid())
	{
		return FReply::Unhandled();
	}
	// From the one that is drawn last to the first.
	FArrangedChildren Layers(EVisibility::Visible);
	Canvas->ArrangeChildren(Canvas->GetTickSpaceGeometry(), Layers);
	bool bUnder = false;
	for (int32 Index = Layers.Num() - 1; Index >= 0; --Index)
	{
		const FArrangedWidget& Layer = Layers[Index];
		if (&Layer.Widget.Get() == &Over)
		{
			bUnder = true;
		}
		else if (bUnder && Layer.Widget->GetVisibility().IsHitTestVisible() && Layer.Geometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			return bSlateDouble ? Layer.Widget->OnMouseButtonDoubleClick(Layer.Geometry, MouseEvent) : Layer.Widget->OnMouseButtonDown(Layer.Geometry, MouseEvent);
		}
	}
	return FReply::Unhandled();
}

FReply SBSGroupMenu::Press(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bSlateDouble)
{
	UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(Owner.Get());
	if (!Panel)
	{
		return FReply::Unhandled();
	}
	const bool bOpen = Panel->IsMenuOpen();
	const int32 Serial = Panel->GetMenu().Serial;
	const bool bLeft = MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton;
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if ((bSlateDouble || FBSMouseWatch::IsDoubleClick()) && Panel->MenuPressWithin(SecondPressSeconds()))
	{
		// The first press of it was the menu's: it chose a row, or closed the menu, or met a row that can't be chosen. The
		// second one is nobody's, also if the menu offers something else there by now, or has gone.
		return FReply::Handled();
	}
	const bool bOwn = bOpen && (bLeft || GroupInBox(Plate, Local));
	if (bOwn)
	{
		Panel->NoteMenuPress(true);
	}
	if (bOpen && GroupInBox(Plate, Local))
	{
		// (What is under the pointer is the last picture's menu: its rows are another one's if a new one has opened since.)
		for (int32 Row = 0; bLeft && Serial == PaintedSerial && Row < Rows.Num(); ++Row)
		{
			if (GroupInBox(Rows[Row], Local))
			{
				Panel->Pick(Row);
				break;
			}
		}
		return FReply::Handled();
	}
	if (bOpen && bLeft)
	{
		Panel->CloseMenu();
		return FReply::Handled();
	}
	// Beside it with another button, or after it has gone: the press is for what lies under this layer. If that
	// opens no other menu, this one closes.
	// (It is noted after it has gone on: the note puts this layer away, and what is away has nothing under it.)
	const FReply Under = BSUIPressUnder(*this, MouseEvent, bSlateDouble);
	Panel->NoteMenuPress(false);
	if (bOpen && Panel->GetMenu().Serial == Serial)
	{
		Panel->CloseMenu();
	}
	return Under;
}

// -------------------------------------------------------------------------------------------------------- the window in the middle

bool SBSGroupAsk::WantsPaint(const FBSUIModel& Model) const
{
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(Owner.Get());
	if (!Panel || !Panel->HasCall())
	{
		ShownNumber = 0;
		bInPicture = false;
		return false;
	}
	return true;
}

bool SBSGroupAsk::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return IsOnFrame(Local);
}

bool SBSGroupAsk::IsOnFrame(const FVector2f& Local) const
{
	return GroupInBox(FBox2f(Frame.Min + FVector2f(0.f, Rise), Frame.Max + FVector2f(0.f, Rise)), Local);
}

void SBSGroupAsk::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	UBSUISubsystem* Subsystem = Owner.Get();
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(Subsystem);
	const FBSNetPartyCall* Asked = Panel ? Panel->GetCall() : nullptr;
	if (!Asked)
	{
		return;
	}
	const FBSNetPartyCall& Call = *Asked;
	if (ShownNumber != Call.Number)
	{
		ShownNumber = Call.Number;
		ShownAt = Model.Now;
		Subsystem->PlaySound(TEXT("window_open"));
	}
	FBSUIStyle& Style = Paint.Style;
	const float Opening = FMath::Clamp(static_cast<float>(Model.Now - ShownAt) / 0.2f, 0.f, 1.f);
	Paint.Alpha *= Opening;
	Rise = AskRise * (1.f - Opening) * (1.f - Opening);
	bInPicture = true;
	Paint.Origin = FVector2f(0.f, Rise);

	// Who it is, with his portrait, and what he wants, in as many lines as the words need.
	const FBSUITypeStyle& Words = Style.Type(TEXT("body"));
	const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
	const float Left = 24.f;
	const float TextLeft = Left + 72.f;
	const FBSArg Who = FBSArg::Plain(TEXT("Name"), Call.Name);
	const FString Says = Call.bAsksToJoin ? BSFMT("{Name} wants to join your group", Who) : BSFMT("{Name} invites you to the group", Who);
	TArray<FString> Lines;
	FBSUIPaint::WrapText(Says, Words.Font, Group.Size.X - TextLeft - Left, Paint.GetScale(), 3, Lines);
	const float Body = FMath::Max(static_cast<float>(Lines.Num()) * Words.LinePx + Small.LinePx + 2.f, 56.f);
	const float Top = 62.f;
	const float Height = Top + Body + 18.f + 42.f + 20.f;
	Frame = FBox2f(FVector2f::ZeroVector, FVector2f(Group.Size.X, Height));
	// (No cross in its corner: it is answered, or it goes by itself.)
	Paint.WindowPanel(Frame);
	Paint.WindowHeader(Frame, BSLOC("Group"), 0.f);

	const FVector2f Face(Left + 28.f, Top + 28.f);
	Paint.DiscFill(Face, 27.f, Style.Color(TEXT("cloak.900")));
	Paint.DiscPiece(BSUIShownPortrait(Style, Subsystem->PortraitFor(Call.RaceId, Call.bFemale)), Face, 26.f, FLinearColor::White);
	Paint.Piece(TEXT("ring_portrait_40"), FBox2f(Face - FVector2f(30.f), Face + FVector2f(30.f)));
	float Y = Top + (Body - (static_cast<float>(Lines.Num()) * Words.LinePx + Small.LinePx + 2.f)) * 0.5f;
	for (const FString& Line : Lines)
	{
		Paint.Text(FBSText::Raw(Line), Words, FBox2f(FVector2f(TextLeft, Y), FVector2f(Group.Size.X - Left, Y + Words.LinePx)), Style.Color(TEXT("ivory")), EBSUIAlign::Left, false);
		Y += Words.LinePx;
	}
	Paint.Text(BSFMT("Level {Level} {Class}", { TEXT("Level"), Call.Level }, { TEXT("Class"), Panel->GetCallClass() }), Small,
		FBox2f(FVector2f(TextLeft, Y + 2.f), FVector2f(Group.Size.X - Left, Y + 2.f + Small.LinePx)), Style.Color(TEXT("ivory.dim")), EBSUIAlign::Left, false);

	const float ButtonsTop = Top + Body + 18.f;
	const float Half = (Group.Size.X - 2.f * Left - 12.f) * 0.5f;
	const bool bReady = Model.Now - ShownAt >= AskGuardSeconds;
	Panel->DrawnNumber = Call.Number;
	Panel->bDrawnReady = bReady;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float X = Left + static_cast<float>(Index) * (Half + 12.f);
		Buttons[Index] = FBox2f(FVector2f(X, ButtonsTop), FVector2f(X + Half, ButtonsTop + 42.f));
		Panel->DrawnButtons[Index] = FBox2f(FVector2f(GetTickSpaceGeometry().LocalToAbsolute(Buttons[Index].Min)), FVector2f(GetTickSpaceGeometry().LocalToAbsolute(Buttons[Index].Max)));
		BSUIPaintButton(Paint, Buttons[Index], Index == 0 ? BSLOC("Accept") : BSLOC("Decline"), Pointer, bReady, Index == 0);
	}
}

FReply SBSGroupAsk::Press(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, bool bSlateDouble)
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const bool bDouble = bSlateDouble || FBSMouseWatch::IsDoubleClick();
	if (bDouble && TookPress.Within(SecondPressSeconds()))
	{
		// The second press of a double click on the window: the next question may stand there by now, a shorter one, or none.
		return FReply::Handled();
	}
	const bool bOnWindow = Subsystem && bInPicture && IsOnFrame(Local);
	if (bOnWindow)
	{
		TookPress.Note();
		if (UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(Subsystem))
		{
			Panel->NoteAskPress();
		}
	}
	else
	{
		TookPress.Clear();
	}
	if (!bOnWindow)
	{
		// (Its part is as high as the longest question needs: below a short one lie the map and the rest. And the part stays
		// a moment after the window has gone, for that second press only.)
		return BSUIPressUnder(*this, MouseEvent, bSlateDouble);
	}
	// (A double click whose first press went to the world, before the window came: it answers nothing either.)
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && !bDouble)
	{
		OnClicked(Subsystem->GetStyle().Group(GroupName), Local, MouseEvent);
	}
	return FReply::Handled();
}

void SBSGroupAsk::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(Subsystem);
	const FBSNetPartyCall* Call = Panel ? Panel->GetCall() : nullptr;
	// Only the question that is drawn is answered: not one that came in its place since.
	if (!Call || Call->Number != ShownNumber || Subsystem->GetModel().Now - ShownAt < AskGuardSeconds)
	{
		return;
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (GroupInBox(Buttons[Index], Local))
		{
			Subsystem->PlaySound(TEXT("click"));
			Panel->Answer(Call->Number, Index == 0);
			return;
		}
	}
}
