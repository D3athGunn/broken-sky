#include "SBSDevPanel.h"
#include "BSDevSettings.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"
#include "SBSHud.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"

namespace BSDevPanel
{
	// The window's sheet, in design pixels from its top left (the frame's header ends at 53).
	constexpr float TabLeft = 22.f;
	constexpr float TabRight = 202.f;
	constexpr float TabTop = 70.f;
	constexpr float TabHeight = 38.f;
	constexpr float TabPitch = 42.f;
	constexpr float ContentLeft = 232.f;
	constexpr float ContentRightGap = 26.f;
	constexpr float ContentTop = 66.f;
	constexpr float ContentBottomGap = 62.f;
	constexpr float TitleHeight = 26.f;
	constexpr float NoteLine = 18.f;
	constexpr float ButtonHeight = 34.f;
	constexpr float RowGap = 8.f;
	constexpr float TallHeight = 62.f;
	constexpr float SmallButton = 118.f;
	constexpr float SectionGap = 16.f;

	bool InBox(const FBox2f& Box, const FVector2f& Point)
	{
		return Point.X >= Box.Min.X && Point.X <= Box.Max.X && Point.Y >= Box.Min.Y && Point.Y <= Box.Max.Y;
	}
}

void SBSDevPanel::Construct(const FArguments& InArgs, UBSDevSubsystem* InOwner)
{
	Owner = InOwner;
	SetVisibility(EVisibility::Collapsed);
}

FVector2D SBSDevPanel::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	const UBSDevSubsystem* Dev = Owner.Get();
	const FVector2f Size = Dev ? Dev->GetWindowSize() : FVector2f(940.f, 660.f);
	return FVector2D(Size.X * Inner, Size.Y * Inner);
}

void SBSDevPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	const UBSDevSubsystem* Dev = Owner.Get();
	if (!Dev)
	{
		return;
	}
	// A press of the window let go elsewhere (the pointer had left it) is no longer the window's.
	if (PressedHere.Num() > 0 && FSlateApplication::IsInitialized())
	{
		const TSet<FKey>& Down = FSlateApplication::Get().GetPressedMouseButtons();
		for (TSet<FKey>::TIterator It = PressedHere.CreateIterator(); It; ++It)
		{
			if (!Down.Contains(*It))
			{
				It.RemoveCurrent();
			}
		}
	}
	// The interface's scale (screen pixels a design pixel) over this widget's own (screen pixels a viewport unit).
	const float Outer = FMath::Max(AllottedGeometry.Scale, 0.01f);
	const float Wanted = FMath::Max(Dev->GetDesignScale() / Outer, 0.1f);
	if (!FMath::IsNearlyEqual(Wanted, Inner, 0.001f))
	{
		Inner = Wanted;
		Invalidate(EInvalidateWidgetReason::Layout);
	}
}

void SBSDevPanel::OnPageChanged()
{
	Scroll = 0.f;
	BuiltPage = INDEX_NONE;
}

FGeometry SBSDevPanel::DesignGeometry(const FGeometry& Geometry) const
{
	const UBSDevSubsystem* Dev = Owner.Get();
	const FVector2f Size = Dev ? Dev->GetWindowSize() : FVector2f(940.f, 660.f);
	return Geometry.MakeChild(Size, FSlateLayoutTransform(Inner));
}

FVector2f SBSDevPanel::ToDesign(const FGeometry& Geometry, const FVector2D& ScreenPosition) const
{
	return FVector2f(DesignGeometry(Geometry).AbsoluteToLocal(ScreenPosition));
}

FBox2f SBSDevPanel::ContentBox() const
{
	const UBSDevSubsystem* Dev = Owner.Get();
	const FVector2f Size = Dev ? Dev->GetWindowSize() : FVector2f(940.f, 660.f);
	return FBox2f(FVector2f(BSDevPanel::ContentLeft, BSDevPanel::ContentTop), FVector2f(Size.X - BSDevPanel::ContentRightGap, Size.Y - BSDevPanel::ContentBottomGap));
}

void SBSDevPanel::Refresh(bool bForce) const
{
	const UBSDevSubsystem* Dev = Owner.Get();
	if (!Dev)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (bForce || BuiltPage != Dev->GetPage() || Now - BuiltAt > 0.25)
	{
		Dev->BuildPage(Dev->GetPage(), Sections);
		BuiltPage = Dev->GetPage();
		BuiltAt = Now;
	}
}

void SBSDevPanel::Layout() const
{
	using namespace BSDevPanel;
	Refresh(false);
	Items.Reset();
	Texts.Reset();
	Rules.Reset();
	const UBSDevSubsystem* Dev = Owner.Get();
	const UBSUISubsystem* UI = Dev ? UBSUISubsystem::Get(Dev) : nullptr;
	if (!Dev || !UI || !UI->GetStyle().IsLoaded())
	{
		return;
	}
	const FVector2f Size = Dev->GetWindowSize();
	const FBox2f Frame(FVector2f::ZeroVector, Size);

	FItem Close;
	Close.Kind = EKind::Close;
	Close.Button.Label = TEXT("close");
	Close.Rect = BSUIWindowCloseButton(Frame);
	Items.Add(Close);
	for (int32 Index = 0; Index < UBSDevSubsystem::NumPages(); ++Index)
	{
		FItem Tab;
		Tab.Kind = EKind::Tab;
		Tab.Index = Index;
		Tab.Rect = FBox2f(FVector2f(TabLeft, TabTop + TabPitch * Index), FVector2f(TabRight, TabTop + TabPitch * Index + TabHeight));
		Tab.Button.Label = UBSDevSubsystem::PageName(Index);
		Items.Add(Tab);
	}

	const FBox2f Content = ContentBox();
	const float Width = Content.GetSize().X;
	const FSlateFontInfo& NoteFont = UI->GetStyle().Type(TEXT("small")).Font;
	const float Scale = Dev->GetDesignScale();
	float Y = Content.Min.Y - Scroll;
	auto AddText = [this](EText Kind, const FBox2f& Rect, const FString& Text)
	{
		FTextItem Item;
		Item.Kind = Kind;
		Item.Rect = Rect;
		Item.Text = Text;
		Texts.Add(Item);
	};
	for (const FBSDevSection& Section : Sections)
	{
		AddText(EText::Title, FBox2f(FVector2f(Content.Min.X, Y), FVector2f(Content.Max.X, Y + TitleHeight - 6.f)), Section.Title);
		Rules.Add(FBox2f(FVector2f(Content.Min.X, Y + TitleHeight - 3.f), FVector2f(Content.Max.X, Y + TitleHeight - 2.f)));
		Y += TitleHeight;
		if (!Section.Note.IsEmpty())
		{
			TArray<FString> Lines;
			FBSUIPaint::WrapText(Section.Note, NoteFont, Width, Scale, 3, Lines);
			for (const FString& Line : Lines)
			{
				AddText(EText::Note, FBox2f(FVector2f(Content.Min.X, Y), FVector2f(Content.Max.X, Y + NoteLine)), Line);
				Y += NoteLine;
			}
			Y += 4.f;
		}
		for (const FBSDevRow& Row : Section.Rows)
		{
			const bool bLabelled = !Row.Label.IsEmpty();
			const float Height = Row.bTall ? TallHeight : ButtonHeight;
			if (bLabelled)
			{
				// The label at the left, its note before the buttons, the buttons at the right.
				const float ButtonsWidth = Row.Buttons.Num() * SmallButton + FMath::Max(Row.Buttons.Num() - 1, 0) * 8.f;
				const float LabelRight = Content.Max.X - ButtonsWidth - 12.f;
				if (Row.bTall)
				{
					// The label, and its note in up to two lines under it.
					AddText(EText::TallLabel, FBox2f(FVector2f(Content.Min.X, Y), FVector2f(LabelRight, Y + 22.f)), Row.Label);
					TArray<FString> NoteLines;
					FBSUIPaint::WrapText(Row.Note, NoteFont, LabelRight - Content.Min.X, Scale, 2, NoteLines);
					for (int32 Line = 0; Line < NoteLines.Num(); ++Line)
					{
						const float Top = Y + 23.f + Line * 18.f;
						AddText(EText::TallNote, FBox2f(FVector2f(Content.Min.X, Top), FVector2f(LabelRight, Top + 18.f)), NoteLines[Line]);
					}
				}
				else
				{
					AddText(EText::Label, FBox2f(FVector2f(Content.Min.X, Y), FVector2f(LabelRight - 104.f, Y + Height)), Row.Label);
					AddText(EText::RowNote, FBox2f(FVector2f(LabelRight - 104.f, Y), FVector2f(LabelRight, Y + Height)), Row.Note);
				}
				float X = Content.Max.X - ButtonsWidth;
				for (const FBSDevButton& Each : Row.Buttons)
				{
					FItem Item;
					Item.Kind = EKind::Button;
					Item.Button = Each;
					Item.RowLabel = Row.Label;
					const float Top = Y + (Height - ButtonHeight) * 0.5f;
					Item.Rect = FBox2f(FVector2f(X, Top), FVector2f(X + SmallButton, Top + ButtonHeight));
					Items.Add(Item);
					X += SmallButton + 8.f;
				}
			}
			else
			{
				const int32 Columns = FMath::Max(Section.Columns, 1);
				const float ButtonWidth = (Width - (Columns - 1) * 10.f) / Columns;
				for (int32 Column = 0; Column < Row.Buttons.Num(); ++Column)
				{
					FItem Item;
					Item.Kind = EKind::Button;
					Item.Button = Row.Buttons[Column];
					const float X = Content.Min.X + Column * (ButtonWidth + 10.f);
					Item.Rect = FBox2f(FVector2f(X, Y), FVector2f(X + ButtonWidth, Y + ButtonHeight));
					Items.Add(Item);
				}
			}
			Y += Height + (bLabelled ? 6.f : RowGap);
		}
		Y += SectionGap;
	}
	ContentHeight = Y + Scroll - Content.Min.Y;
	// Only what lies wholly inside the content's box is drawn and takes a click.
	for (FItem& Item : Items)
	{
		if (Item.Kind == EKind::Button)
		{
			Item.bShown = Item.Rect.Min.Y >= Content.Min.Y - 0.5f && Item.Rect.Max.Y <= Content.Max.Y + 0.5f;
		}
	}
}

void SBSDevPanel::Activate(const FItem& Item)
{
	UBSDevSubsystem* Dev = Owner.Get();
	if (!Dev)
	{
		return;
	}
	Dev->NoteActivated(ItemKey(Item));
	switch (Item.Kind)
	{
	case EKind::Close:
		Dev->SetPanelOpen(false, Dev->ClickWhy(TEXT("its X")));
		break;
	case EKind::Tab:
		if (const UBSUISubsystem* UI = UBSUISubsystem::Get(Dev))
		{
			UI->PlaySound(TEXT("click"));
		}
		Dev->SetPage(Item.Index);
		break;
	case EKind::Button:
	default:
		Dev->Press(Item.Button);
		BuiltPage = INDEX_NONE;   // a switch's state shows at once
		break;
	}
}

FReply SBSDevPanel::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSDevSubsystem* Dev = Owner.Get();
	if (!Dev || !Dev->IsPanelOpen())
	{
		return FReply::Unhandled();
	}
	PressedHere.Add(MouseEvent.GetEffectingButton());
	// An unattended test run: a press that Windows holds (a person at the desktop) is the panel's, so it reaches nothing
	// under it, and it activates nothing.
	if (!Dev->IsTestClick() && Dev->LeaveDesktopAlone(MouseEvent.GetEffectingButton(), TEXT("a press on the panel")))
	{
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	const FVector2f Local = ToDesign(MyGeometry, MouseEvent.GetScreenSpacePosition());
	Layout();
	for (const FItem& Item : Items)
	{
		if (Item.bShown && BSDevPanel::InBox(Item.Rect, Local))
		{
			const FItem Copy = Item;
			Activate(Copy);
			break;
		}
	}
	return FReply::Handled();
}

FReply SBSDevPanel::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// A release whose press was not the window's (a drag of the camera begun on the world, the panel opened over it)
	// goes on to the game, so the hold ends there as it would; button by button, so that a left press on the window
	// never takes the release of a right hold begun on the world.
	if (PressedHere.Remove(MouseEvent.GetEffectingButton()) == 0)
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}

FReply SBSDevPanel::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SBSDevPanel::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The window needs no move of its own (its hover reads the pointer): a drag of the camera across it goes on.
	return FReply::Unhandled();
}

FReply SBSDevPanel::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FBox2f Content = ContentBox();
	const float Most = FMath::Max(ContentHeight - Content.GetSize().Y, 0.f);
	Scroll = FMath::Clamp(Scroll - MouseEvent.GetWheelDelta() * 60.f, 0.f, Most);
	return FReply::Handled();
}

FString SBSDevPanel::ItemKey(const FItem& Item)
{
	FString Key = Item.RowLabel.IsEmpty() ? Item.Button.Label : FString::Printf(TEXT("%s: %s"), *Item.RowLabel, *Item.Button.Label);
	if (!Item.Button.Line.IsEmpty())
	{
		Key += FString::Printf(TEXT(" (%s)"), *Item.Button.Line);
	}
	return Key;
}

bool SBSDevPanel::FindButton(const FString& Words, FVector2f& OutAbsolute, FString& OutLabel)
{
	const FString Wanted = Words.TrimStartAndEnd();
	if (Wanted.IsEmpty())
	{
		return false;
	}
	Refresh(true);
	Layout();
	if (Items.Num() == 0)
	{
		// No interface (no kit, no style): nothing is drawn, so nothing can be clicked.
		return false;
	}
	int32 Found = INDEX_NONE;
	if (Wanted.Equals(TEXT("close"), ESearchCase::IgnoreCase))
	{
		Found = Items.IndexOfByPredicate([](const FItem& Item) { return Item.Kind == EKind::Close; });
	}
	// "Row: Button" names a button of a labelled row (the beginning of the row's label is enough); words that are a
	// button's whole label are that button.
	FString RowWords;
	FString ButtonWords = Wanted;
	const bool bWhole = Items.ContainsByPredicate([&Wanted](const FItem& Item) { return Item.Button.Label.Equals(Wanted, ESearchCase::IgnoreCase); });
	if (!bWhole && Wanted.Split(TEXT(": "), &RowWords, &ButtonWords))
	{
		RowWords.TrimStartAndEndInline();
		ButtonWords.TrimStartAndEndInline();
	}
	if (ButtonWords.IsEmpty())
	{
		return false;
	}
	auto Matches = [&RowWords, &ButtonWords](const FItem& Item, bool bExact)
	{
		if (!RowWords.IsEmpty() && !Item.RowLabel.StartsWith(RowWords, ESearchCase::IgnoreCase))
		{
			return false;
		}
		const FString& Label = Item.Button.Label;
		return bExact ? Label.Equals(ButtonWords, ESearchCase::IgnoreCase) : Label.StartsWith(ButtonWords, ESearchCase::IgnoreCase);
	};
	for (int32 Pass = 0; Pass < 2 && Found == INDEX_NONE; ++Pass)
	{
		// The page's buttons first, then the tabs; the exact words before a beginning of them.
		for (const EKind Kind : { EKind::Button, EKind::Tab })
		{
			for (int32 Index = 0; Index < Items.Num() && Found == INDEX_NONE; ++Index)
			{
				if (Items[Index].Kind == Kind && Matches(Items[Index], Pass == 0))
				{
					Found = Index;
				}
			}
		}
	}
	if (Found == INDEX_NONE)
	{
		return false;
	}
	if (!Items[Found].bShown)
	{
		// Scrolled into the middle of the content's box.
		const FBox2f Content = ContentBox();
		const float Most = FMath::Max(ContentHeight - Content.GetSize().Y, 0.f);
		Scroll = FMath::Clamp(Scroll + Items[Found].Rect.GetCenter().Y - Content.GetCenter().Y, 0.f, Most);
		const FString Label = Items[Found].Button.Label;
		const FString Row = Items[Found].RowLabel;
		const EKind Kind = Items[Found].Kind;
		Layout();
		Found = Items.IndexOfByPredicate([&Label, &Row, Kind](const FItem& Item) { return Item.Kind == Kind && Item.Button.Label == Label && Item.RowLabel == Row; });
		if (Found == INDEX_NONE || !Items[Found].bShown)
		{
			return false;
		}
	}
	OutLabel = ItemKey(Items[Found]);
	OutAbsolute = FVector2f(DesignGeometry(GetTickSpaceGeometry()).LocalToAbsolute(FVector2D(Items[Found].Rect.GetCenter())));
	return true;
}

int32 SBSDevPanel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UBSDevSubsystem* Dev = Owner.Get();
	const UBSUISubsystem* UI = Dev ? UBSUISubsystem::Get(Dev) : nullptr;
	if (!Dev || !Dev->IsPanelOpen() || !UI || !UI->GetStyle().IsLoaded())
	{
		return LayerId;
	}
	FBSUIStyle& Style = UI->GetStyle();
	const FGeometry Design = DesignGeometry(AllottedGeometry);
	FBSUIPaint Paint(Style, Design, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A);
	const FVector2f Pointer(Design.AbsoluteToLocal(FVector2D(UI->GetPointerAbsolute())));
	const FVector2f Size = Dev->GetWindowSize();
	const FBox2f Frame(FVector2f::ZeroVector, Size);
	Layout();

	BSUIPaintWindowFrame(Paint, Frame, TEXT("Admin panel"), Pointer);
	// The tabs, the rule beside them, the page.
	for (const FItem& Item : Items)
	{
		if (Item.Kind != EKind::Tab)
		{
			continue;
		}
		const bool bSelected = Item.Index == Dev->GetPage();
		if (bSelected)
		{
			Paint.Piece(TEXT("plate_row_selected"), Item.Rect);
		}
		else if (BSDevPanel::InBox(Item.Rect, Pointer))
		{
			Paint.Piece(TEXT("plate_row_hover"), Item.Rect);
		}
		Paint.Text(Item.Button.Label, Style.Type(bSelected ? TEXT("body.bold") : TEXT("body")), FBox2f(Item.Rect.Min + FVector2f(14.f, 0.f), Item.Rect.Max - FVector2f(8.f, 0.f)),
			Style.Color(bSelected ? TEXT("ivory") : TEXT("thread.300")), EBSUIAlign::Left);
	}
	Paint.Text(TEXT("F1 or Esc closes it"), Style.Type(TEXT("small")), FBox2f(FVector2f(BSDevPanel::TabLeft + 14.f, Size.Y - 52.f), FVector2f(BSDevPanel::TabRight, Size.Y - 30.f)),
		Style.Color(TEXT("ivory.soft")), EBSUIAlign::Left);
	Paint.Fill(FBox2f(FVector2f(BSDevPanel::ContentLeft - 16.f, 64.f), FVector2f(BSDevPanel::ContentLeft - 15.f, Size.Y - 24.f)), Style.Color(TEXT("thread.400"), 0.26f));

	const FBox2f Content = ContentBox();
	auto Inside = [&Content](const FBox2f& Rect) { return Rect.Min.Y >= Content.Min.Y - 0.5f && Rect.Max.Y <= Content.Max.Y + 0.5f; };
	for (const FBox2f& Rule : Rules)
	{
		if (Inside(Rule))
		{
			Paint.Fill(Rule, Style.Color(TEXT("thread.400"), 0.26f));
		}
	}
	for (const FTextItem& Text : Texts)
	{
		if (!Inside(Text.Rect))
		{
			continue;
		}
		switch (Text.Kind)
		{
		case EText::Title:
			Paint.Text(Text.Text, Style.Type(TEXT("label")), Text.Rect, Style.Color(TEXT("thread.400")), EBSUIAlign::Left);
			break;
		case EText::Note:
			Paint.Text(Text.Text, Style.Type(TEXT("small")), Text.Rect, Style.Color(TEXT("ivory.soft")), EBSUIAlign::Left);
			break;
		case EText::Label:
			Paint.Text(Text.Text, Style.Type(TEXT("body")), Text.Rect, Style.Color(TEXT("ivory")), EBSUIAlign::Left);
			break;
		case EText::RowNote:
			Paint.Text(Text.Text, Style.Type(TEXT("small")), Text.Rect, Style.Color(TEXT("ivory.dim")), EBSUIAlign::Right);
			break;
		case EText::TallLabel:
			Paint.Text(Text.Text, Style.Type(TEXT("body.bold")), Text.Rect, Style.Color(TEXT("ivory")), EBSUIAlign::Left);
			break;
		case EText::TallNote:
		default:
			Paint.Text(Text.Text, Style.Type(TEXT("small")), Text.Rect, Style.Color(TEXT("ivory.soft")), EBSUIAlign::Left);
			break;
		}
	}
	for (const FItem& Item : Items)
	{
		if (Item.Kind == EKind::Button && Item.bShown)
		{
			const FBSDevButton& Button = Item.Button;
			const FBSUIItem* Sample = Button.ItemId.IsNone() ? nullptr : UI->GetBag().FindItem(Button.ItemId);
			if (!Sample)
			{
				BSUIPaintButton(Paint, Item.Rect, Button.Label, Pointer, Button.bEnabled, Button.bOn);
				continue;
			}
			BSUIPaintButton(Paint, Item.Rect, FString(), Pointer, Button.bEnabled, Button.bOn);
			const FBox2f Icon(Item.Rect.Min + FVector2f(5.f, 3.f), Item.Rect.Min + FVector2f(33.f, 31.f));
			Paint.Item(Sample->Icon, Icon, Sample->QualityToken, UI->GetBag().IsWorn(Button.ItemId));
			FBox2f Label = Item.Rect;
			Label.Min.X += 38.f;
			Label.Max.X -= 29.f;
			Paint.Text(Button.Label, Style.Type(TEXT("small.bold")), Label, Style.Color(TEXT("ivory")), EBSUIAlign::Left);
			FBox2f Count = Item.Rect;
			Count.Max.X -= 8.f;
			Paint.Text(FString::FromInt(Button.PieceCount), Style.Type(TEXT("small.bold")), Count,
				Style.Color(TEXT("thread.400")), EBSUIAlign::Right);
		}
	}
	// The class rehearsal has one page of up to 48 pieces. Show the same icons as the bag,
	// including which of them the hero is wearing, without closing the panel between choices.
	if (Dev->GetPage() == UBSDevSubsystem::PageByWord(TEXT("Weapons")))
	{
		const FBSUIBag& Bag = UI->GetBag();
		const auto& Slots = Bag.GetSlots();
		const float Top = Content.Min.Y + ContentHeight - Scroll - BSDevPanel::SectionGap + 3.f;
		const float Pitch = FMath::Min(Content.GetSize().X / 16.f, (Content.Max.Y - Top) / 3.f);
		const float Left = Content.GetCenter().X - 8.f * Pitch;
		for (int32 I = 0; I < Slots.Num() && I < 48 && Pitch > 5.f; ++I)
		{
			const FVector2f Start(Left + (I % 16) * Pitch, Top + (I / 16) * Pitch);
			const FBox2f Rect(Start, Start + FVector2f(Pitch - 2.f, Pitch - 2.f));
			const FBSUIItem* Piece = Bag.FindItem(Slots[I].ItemId);
			if (Piece)
			{
				Paint.Item(Piece->Icon, Rect.ExpandBy(-1.f), Piece->QualityToken, Bag.IsWorn(Piece->Id));
				Paint.Piece(TEXT("slot_line"), Rect);
			}
			else Paint.Piece(TEXT("slot_empty"), Rect);
		}
	}
	// A thin bar at the right when the page is taller than its box.
	const float Visible = Content.GetSize().Y;
	if (ContentHeight > Visible + 1.f)
	{
		const float Track = Visible;
		const float Thumb = FMath::Max(Track * Visible / ContentHeight, 24.f);
		const float Top = Content.Min.Y + (Track - Thumb) * (Scroll / FMath::Max(ContentHeight - Visible, 1.f));
		Paint.Fill(FBox2f(FVector2f(Size.X - 16.f, Content.Min.Y), FVector2f(Size.X - 13.f, Content.Max.Y)), Style.Color(TEXT("thread.400"), 0.12f));
		Paint.Fill(FBox2f(FVector2f(Size.X - 16.f, Top), FVector2f(Size.X - 13.f, Top + Thumb)), Style.Color(TEXT("thread.400"), 0.6f));
	}
	// The foot: what is happening, or the last answer.
	const FString Busy = Dev->DescribeBusy();
	const FString& Said = Busy.IsEmpty() ? Dev->GetAnswer() : Busy;
	Paint.Text(Said, Style.Type(TEXT("small")), FBox2f(FVector2f(Content.Min.X, Size.Y - 52.f), FVector2f(Content.Max.X, Size.Y - 30.f)),
		Style.Color(Busy.IsEmpty() && Dev->IsAnswerBad() ? TEXT("chat.error") : TEXT("ivory.soft")), EBSUIAlign::Left);
	return Paint.GetLayer();
}
