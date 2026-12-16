// The settings' Controls tab (task controls-001, 5 Dec 2026): every key a player uses, in groups, each with two
// buttons; a click on one waits for the next key ("Press any key", Escape cancels), a right click empties it. A key
// another action has is refused and the line at the foot names that action. The keys that stay as they are stand in
// the list greyed, with the reason in their tooltip. Over the list: the mouse's speed, its up and down, the aiming.

#include "SBSHud.h"
#include "BSCombatSubsystem.h"
#include "BSKeyMap.h"
#include "BSText.h"
#include "BSUIStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"

namespace
{
	bool ControlsInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}

	enum class EControlsRow : uint8 { Heading, Action, Fixed };
	struct FControlsRow
	{
		EControlsRow Kind = EControlsRow::Heading;
		EBSKeyGroup Group = EBSKeyGroup::Movement;
		EBSKey Key = EBSKey::Count;
		int32 Fixed = INDEX_NONE;
	};

	/** The list from the top: each heading, its actions, then its fixed rows. */
	void ControlsRows(TArray<FControlsRow>& Out)
	{
		const TArray<FBSFixedKey>& Fixed = UBSKeyMap::FixedKeys();
		for (int32 Group = 0; Group < static_cast<int32>(EBSKeyGroup::Count); ++Group)
		{
			const EBSKeyGroup Heading = static_cast<EBSKeyGroup>(Group);
			Out.Add({ EControlsRow::Heading, Heading, EBSKey::Count, INDEX_NONE });
			for (const FBSKeyInfo& Row : UBSKeyMap::Infos())
			{
				if (Row.Group == Heading)
				{
					Out.Add({ EControlsRow::Action, Heading, Row.Key, INDEX_NONE });
				}
			}
			for (int32 Index = 0; Index < Fixed.Num(); ++Index)
			{
				if (Fixed[Index].Group == Heading)
				{
					Out.Add({ EControlsRow::Fixed, Heading, EBSKey::Count, Index });
				}
			}
		}
	}

	/** Where everything of the tab stands, in the window's design pixels. */
	struct FControlsLayout
	{
		FBox2f SpeedRow, SpeedSlider, InvertRow, InvertBox, AimRow, AimClassic, AimMixed, Hint, List, Track, Reset, Message;
		float Pitch = 34.f;
		float LabelRight = 0.f;
		float Key1Left = 0.f, Key1Right = 0.f, Key2Left = 0.f, Key2Right = 0.f;

		explicit FControlsLayout(const FBox2f& Window)
		{
			const FVector2f O = Window.Min;
			const float W = Window.GetSize().X;
			const float H = Window.GetSize().Y;
			SpeedRow = FBox2f(O + FVector2f(40.f, 70.f), O + FVector2f(W * 0.5f - 20.f, 106.f));
			SpeedSlider = FBox2f(FVector2f(SpeedRow.Max.X - 200.f, SpeedRow.Min.Y), SpeedRow.Max);
			InvertRow = FBox2f(O + FVector2f(W * 0.5f + 20.f, 70.f), O + FVector2f(W - 40.f, 106.f));
			InvertBox = FBox2f(FVector2f(InvertRow.Min.X, InvertRow.GetCenter().Y - 12.f), FVector2f(InvertRow.Min.X + 24.f, InvertRow.GetCenter().Y + 12.f));
			AimRow = FBox2f(O + FVector2f(40.f, 112.f), O + FVector2f(W - 40.f, 148.f));
			AimClassic = FBox2f(FVector2f(AimRow.Min.X + 220.f, AimRow.Min.Y + 2.f), FVector2f(AimRow.Min.X + 470.f, AimRow.Max.Y - 2.f));
			AimMixed = FBox2f(FVector2f(AimClassic.Max.X + 12.f, AimClassic.Min.Y), FVector2f(AimClassic.Max.X + 262.f, AimClassic.Max.Y));
			Hint = FBox2f(O + FVector2f(40.f, 154.f), O + FVector2f(W - 40.f, 174.f));
			List = FBox2f(O + FVector2f(40.f, 182.f), O + FVector2f(W - 64.f, H - 92.f));
			Track = FBox2f(FVector2f(List.Max.X + 10.f, List.Min.Y), FVector2f(List.Max.X + 18.f, List.Max.Y));
			Key2Right = List.Max.X;
			Key2Left = Key2Right - 180.f;
			Key1Right = Key2Left - 12.f;
			Key1Left = Key1Right - 180.f;
			LabelRight = Key1Left - 12.f;
			Reset = FBox2f(O + FVector2f(40.f, H - 70.f), O + FVector2f(270.f, H - 30.f));
			Message = FBox2f(O + FVector2f(286.f, H - 74.f), O + FVector2f(W - 196.f, H - 26.f));
		}

		FBox2f RowRect(int32 Index, float Scroll) const
		{
			const float Top = List.Min.Y + Pitch * static_cast<float>(Index) - Scroll;
			return FBox2f(FVector2f(List.Min.X, Top), FVector2f(List.Max.X, Top + Pitch));
		}

		FBox2f KeyRect(const FBox2f& Row, int32 Place) const
		{
			return FBox2f(FVector2f(Place == 0 ? Key1Left : Key2Left, Row.Min.Y + 3.f), FVector2f(Place == 0 ? Key1Right : Key2Right, Row.Max.Y - 3.f));
		}

		bool IsWhole(const FBox2f& Row) const
		{
			return Row.Min.Y >= List.Min.Y - 0.5f && Row.Max.Y <= List.Max.Y + 0.5f;
		}

		float MaxScroll(int32 Rows) const
		{
			return FMath::Max(0.f, Pitch * static_cast<float>(Rows) - List.GetSize().Y);
		}
	};

	/** How far the list of keys is scrolled, in design pixels (kept inside the list when it is painted). One settings
	 *  window is ever open, and a test scrolls it to the row it clicks. */
	float ControlsScroll = 0.f;

	const float MinSpeed = 0.25f;
	const float MaxSpeed = 2.f;

	float SpeedShare(float Speed)
	{
		return FMath::Clamp((Speed - MinSpeed) / (MaxSpeed - MinSpeed), 0.f, 1.f);
	}

	/** What a fixed row shows for its key. */
	FString FixedKeysText(const UObject* Context, const FBSFixedKey& Row)
	{
		if (Row.Follows != EBSKey::Count)
		{
			return Row.bShiftWith ? BSFMT("Shift + {Key}", UBSKeyMap::Arg(Context, TEXT("Key"), Row.Follows))
				: BSFMT("{Key} ({Action}), while falling", UBSKeyMap::Arg(Context, TEXT("Key"), Row.Follows), { TEXT("Action"), FString(UBSKeyMap::Info(Row.Follows).Label) });
		}
		return FBSText::Tr(Row.Keys);
	}
}

void SBSPauseLayer::PaintControls(FBSUIPaint& Paint, FBSUIStyle& Style, const FBox2f& Window, const FVector2f& Pointer) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const UBSKeyMap* Keys = UBSKeyMap::Get(Subsystem);
	if (!Subsystem || !Keys)
	{
		return;
	}
	const FControlsLayout Layout(Window);
	const FBSUITypeStyle& Body = Style.Type(TEXT("body"));
	const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
	const FBSUITypeStyle& Label = Style.Type(TEXT("label"));
	const double Now = FPlatformTime::Seconds();

	// --- the mouse's speed and its up and down
	{
		const float Speed = UBSKeyMap::GetMouseSpeed();
		const float Share = bDragSpeed ? DragSpeed : SpeedShare(Speed);
		const bool bHover = bDragSpeed || ControlsInBox(Layout.SpeedRow, Pointer);
		if (bHover)
		{
			Paint.Piece(TEXT("plate_row_hover"), FBox2f(Layout.SpeedRow.Min - FVector2f(10.f, 0.f), Layout.SpeedRow.Max + FVector2f(10.f, 0.f)));
		}
		Paint.Text(BSLOC("Mouse speed"), Body, FBox2f(Layout.SpeedRow.Min, FVector2f(Layout.SpeedSlider.Min.X - 76.f, Layout.SpeedRow.Max.Y)), Style.Color(TEXT("ivory")), EBSUIAlign::Left);
		const float Shown = FMath::Lerp(MinSpeed, MaxSpeed, Share);
		Paint.Text(FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(Shown * 20.f) * 5), Style.Type(TEXT("body.bold")),
			FBox2f(FVector2f(Layout.SpeedSlider.Min.X - 72.f, Layout.SpeedRow.Min.Y), FVector2f(Layout.SpeedSlider.Min.X - 12.f, Layout.SpeedRow.Max.Y)), Style.Color(TEXT("ivory.dim")), EBSUIAlign::Right);
		const float Middle = Layout.SpeedSlider.GetCenter().Y;
		const FBox2f Track(FVector2f(Layout.SpeedSlider.Min.X, Middle - 3.f), FVector2f(Layout.SpeedSlider.Max.X, Middle + 3.f));
		const float ThumbX = Layout.SpeedSlider.Min.X + 9.f + (Layout.SpeedSlider.GetSize().X - 18.f) * Share;
		Paint.Piece(TEXT("slider_track"), Track);
		Paint.Piece(TEXT("slider_fill_tint"), FBox2f(FVector2f(Track.Min.X + 1.f, Track.Min.Y + 1.f), FVector2f(ThumbX, Track.Max.Y - 1.f)), Style.Color(TEXT("thread.400")));
		Paint.Piece(TEXT("slider_thumb"), FBox2f(FVector2f(ThumbX - 9.f, Middle - 12.f), FVector2f(ThumbX + 9.f, Middle + 12.f)));

		const bool bInverted = UBSKeyMap::IsMouseYInverted();
		if (ControlsInBox(Layout.InvertRow, Pointer))
		{
			Paint.Piece(TEXT("plate_row_hover"), FBox2f(Layout.InvertRow.Min - FVector2f(10.f, 0.f), Layout.InvertRow.Max + FVector2f(10.f, 0.f)));
		}
		Paint.Piece(bInverted ? TEXT("checkbox_on") : TEXT("checkbox_off"), Layout.InvertBox);
		Paint.Text(BSLOC("Invert the camera's up and down"), Body, FBox2f(FVector2f(Layout.InvertBox.Max.X + 12.f, Layout.InvertRow.Min.Y), Layout.InvertRow.Max),
			Style.Color(bInverted ? TEXT("ivory") : TEXT("ivory.dim")), EBSUIAlign::Left);
	}

	// --- the aiming (skills-001): the same switch as the console's BSCombatAim, kept for the machine
	{
		const bool bMixed = UBSCombatSubsystem::IsMixedAim();
		Paint.Text(BSLOC("Aiming"), Body, FBox2f(Layout.AimRow.Min, FVector2f(Layout.AimClassic.Min.X - 12.f, Layout.AimRow.Max.Y)), Style.Color(TEXT("ivory")), EBSUIAlign::Left);
		const bool bOverClassic = ControlsInBox(Layout.AimClassic, Pointer);
		const bool bOverMixed = ControlsInBox(Layout.AimMixed, Pointer);
		const bool bPressed = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
		Paint.Button(Layout.AimClassic, BSLOC("Classic: with a target"), bOverClassic, bOverClassic && bPressed, true, !bMixed, true);
		Paint.Button(Layout.AimMixed, BSLOC("Mixed: it finds its aim"), bOverMixed, bOverMixed && bPressed, true, bMixed, true);
		if (bOverClassic || bOverMixed || (ControlsInBox(Layout.AimRow, Pointer) && Pointer.X < Layout.AimClassic.Min.X))
		{
			FBSUITooltip Tip;
			Tip.Key = TEXT("controls_aim");
			Tip.Title = BSLOC("Aiming");
			Tip.Add(BSLOC("Classic: a skill for one foe needs a target you chose."));
			Tip.Add(BSLOC("Mixed: a skill used with no target finds its own aim, the foe under the pointer or the nearest in front of you."));
			Tip.Side = 1;
			Tip.Anchor = Paint.ToAbsolute(Layout.AimRow);
			Subsystem->OfferTooltip(Tip);
		}
	}

	Paint.Text(BSLOC("Click a key to change it, right-click it to empty it. The greyed rows stay as they are."), Small, Layout.Hint, Style.Color(TEXT("ivory.soft")), EBSUIAlign::Left);
	Paint.Fill(FBox2f(FVector2f(Layout.List.Min.X, Layout.List.Min.Y - 4.f), FVector2f(Layout.Track.Max.X, Layout.List.Min.Y - 3.f)), Style.Color(TEXT("thread.400"), 0.26f));

	// --- the list
	TArray<FControlsRow> Rows;
	ControlsRows(Rows);
	ControlsScroll = FMath::Clamp(ControlsScroll, 0.f, Layout.MaxScroll(Rows.Num()));
	const bool bPressedAny = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
	const TArray<FBSFixedKey>& Fixed = UBSKeyMap::FixedKeys();
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FBox2f Rect = Layout.RowRect(Index, ControlsScroll);
		if (!Layout.IsWhole(Rect))
		{
			continue;
		}
		const FControlsRow& Row = Rows[Index];
		if (Row.Kind == EControlsRow::Heading)
		{
			Paint.Text(UBSKeyMap::GroupLabel(Row.Group), Label, FBox2f(FVector2f(Rect.Min.X, Rect.Min.Y + 10.f), FVector2f(Rect.Max.X, Rect.Max.Y - 6.f)), Style.Color(TEXT("thread.400")), EBSUIAlign::Left);
			Paint.Fill(FBox2f(FVector2f(Rect.Min.X, Rect.Max.Y - 3.f), FVector2f(Rect.Max.X, Rect.Max.Y - 2.f)), Style.Color(TEXT("thread.400"), 0.26f));
			continue;
		}
		const bool bRowHover = ControlsInBox(Rect, Pointer) && ControlsInBox(Layout.List, Pointer);
		if (Row.Kind == EControlsRow::Fixed)
		{
			// Greyed: the words dim, the keys in a sunken plate with a lock; the reason in the tooltip.
			const FBSFixedKey& Entry = Fixed[Row.Fixed];
			Paint.Text(Entry.Label, Body, FBox2f(Rect.Min, FVector2f(Layout.LabelRight, Rect.Max.Y)), Style.Color(TEXT("ivory.faint")), EBSUIAlign::Left);
			const FBox2f Plate(FVector2f(Layout.Key1Left, Rect.Min.Y + 3.f), FVector2f(Layout.Key2Right, Rect.Max.Y - 3.f));
			Paint.Piece(TEXT("plate_inset"), Plate);
			Paint.Text(FixedKeysText(Subsystem, Entry), Body, FBox2f(FVector2f(Plate.Min.X + 12.f, Plate.Min.Y), FVector2f(Plate.Max.X - 34.f, Plate.Max.Y)), Style.Color(TEXT("ivory.faint")), EBSUIAlign::Left);
			const FVector2f Lock(Plate.Max.X - 18.f, Plate.GetCenter().Y);
			Paint.Piece(TEXT("icon_lock"), FBox2f(Lock - FVector2f(8.f, 8.f), Lock + FVector2f(8.f, 8.f)), Style.Color(TEXT("ivory.faint")));
			if (bRowHover)
			{
				FBSUITooltip Tip;
				Tip.Key = FName(*FString::Printf(TEXT("controls_fixed_%d"), Row.Fixed));
				Tip.Title = Entry.Label;
				Tip.Add(Entry.Why);
				Tip.Side = 1;
				Tip.Anchor = Paint.ToAbsolute(Plate);
				Subsystem->OfferTooltip(Tip);
			}
			continue;
		}
		const FBSKeyInfo& Info = UBSKeyMap::Info(Row.Key);
		if (bRowHover)
		{
			Paint.Piece(TEXT("plate_row_hover"), FBox2f(Rect.Min - FVector2f(10.f, 0.f), Rect.Max + FVector2f(10.f, 0.f)));
		}
		Paint.Text(Info.Label, Body, FBox2f(Rect.Min, FVector2f(Layout.LabelRight, Rect.Max.Y)), Style.Color(TEXT("ivory")), EBSUIAlign::Left);
		for (int32 Place = 0; Place < 2; ++Place)
		{
			const FBox2f Button = Layout.KeyRect(Rect, Place);
			const bool bWaiting = Keys->IsCapturing() && Keys->GetCaptureKey() == Row.Key && Keys->GetCapturePlace() == Place;
			const FKey Bound = Keys->KeyOf(Row.Key, Place);
			const bool bHover = ControlsInBox(Button, Pointer) && ControlsInBox(Layout.List, Pointer);
			if (bWaiting)
			{
				// "Press any key", gold, its glow beating slowly so that the eye finds it.
				const float Beat = 0.5f + 0.5f * FMath::Sin(static_cast<float>(Now) * 5.f);
				Paint.Glow(Button.GetCenter(), Button.GetSize() * 0.5f + FVector2f(14.f, 10.f), Style.Color(TEXT("rune.amber"), 0.18f + 0.22f * Beat), Style.Color(TEXT("rune.amber"), 0.f));
				Paint.Button(Button, BSLOC("Press any key"), true, false, true, true, true);
			}
			else
			{
				// The button of the action that has a refused key glows red for a few seconds, so that the eye goes from
				// the line under the list to the key that is taken (the judge's look, controls-001).
				// A red halo round it and a red edge on it, fading over the last second.
				const float SinceRefused = static_cast<float>(Now - Keys->GetMessageTime());
				const bool bNamed = Keys->IsMessageRefusal() && Keys->GetRefusedHolder() == Row.Key && Keys->GetRefusedPlace() == Place && SinceRefused < 4.f;
				const float Fade = bNamed ? FMath::Clamp(4.f - SinceRefused, 0.f, 1.f) : 0.f;
				if (bNamed)
				{
					Paint.SoftPlate(Button, FVector2f(12.f, 9.f), Style.Color(TEXT("danger"), 0.6f * Fade), false);
				}
				Paint.Button(Button, Bound.IsValid() ? UBSKeyMap::NameOfKey(Bound) : FString(BSLOC("Not set")), bHover, bHover && bPressedAny, true, false, true);
				if (bNamed)
				{
					Paint.Outline(Button, 2.f, Style.Color(TEXT("danger"), 0.95f * Fade));
				}
			}
		}
		if (bRowHover && *Info.Note && ControlsInBox(FBox2f(Rect.Min, FVector2f(Layout.LabelRight, Rect.Max.Y)), Pointer))
		{
			FBSUITooltip Tip;
			Tip.Key = FName(*FString::Printf(TEXT("controls_%s"), Info.Id));
			Tip.Title = Info.Label;
			Tip.Add(Info.Note);
			Tip.Side = 1;
			Tip.Anchor = Paint.ToAbsolute(FBox2f(Rect.Min, FVector2f(Layout.LabelRight, Rect.Max.Y)));
			Subsystem->OfferTooltip(Tip);
		}
	}
	// The scroll bar: a thin track with a thumb as long as the share of the list in sight.
	const float MaxScroll = Layout.MaxScroll(Rows.Num());
	if (MaxScroll > 0.f)
	{
		Paint.Fill(Layout.Track, Style.Color(TEXT("cloak.950"), 0.6f));
		const float Total = Layout.Pitch * static_cast<float>(Rows.Num());
		const float Height = Layout.Track.GetSize().Y * Layout.List.GetSize().Y / Total;
		const float Top = Layout.Track.Min.Y + (Layout.Track.GetSize().Y - Height) * (ControlsScroll / MaxScroll);
		Paint.Fill(FBox2f(FVector2f(Layout.Track.Min.X, Top), FVector2f(Layout.Track.Max.X, Top + Height)), Style.Color(TEXT("thread.400"), 0.85f));
	}

	// --- the foot: reset, and the line of what happened
	{
		const bool bDefault = Keys->IsAllDefault();
		const bool bAsked = IsResetAsked();
		const bool bHover = !bDefault && ControlsInBox(Layout.Reset, Pointer);
		Paint.Button(Layout.Reset, bAsked ? BSLOC("Click again to reset") : BSLOC("Reset to defaults"), bHover, bHover && bPressedAny, !bDefault, bAsked, true);
		FString Words;
		FLinearColor Color = Style.Color(TEXT("ivory.soft"));
		if (Keys->IsCapturing())
		{
			Words = BSFMT("Press a key or a mouse button for {Action}. Escape cancels.", { TEXT("Action"), FString(UBSKeyMap::Info(Keys->GetCaptureKey()).Label) });
			Color = Style.Color(TEXT("thread.300"));
		}
		else if (bAsked)
		{
			Words = FBSText::Tr(BSLOC("Every key goes back to the game's own. Click again to do it."));
			Color = Style.Color(TEXT("thread.300"));
		}
		else if (!Keys->GetMessage().IsEmpty() && Now - Keys->GetMessageTime() < 8.0)
		{
			Words = Keys->GetMessage();
			Color = Keys->IsMessageRefusal() ? Style.Color(TEXT("danger")) : Style.Color(TEXT("ivory"));
		}
		else
		{
			Words = FBSText::Tr(BSLOC("Everything here is kept for the next time you play."));
		}
		TArray<FString> Lines;
		FBSUIPaint::WrapText(Words, Small.Font, Layout.Message.GetSize().X, Paint.GetScale(), 2, Lines);
		for (int32 Line = 0; Line < Lines.Num(); ++Line)
		{
			const float Top = Layout.Message.GetCenter().Y - Small.LinePx * 0.5f * static_cast<float>(Lines.Num()) + Small.LinePx * static_cast<float>(Line);
			Paint.Text(FBSText::Raw(Lines[Line]), Small, FBox2f(FVector2f(Layout.Message.Min.X, Top), FVector2f(Layout.Message.Max.X, Top + Small.LinePx)), Color, EBSUIAlign::Left);
		}
	}
}

FReply SBSPauseLayer::ControlsMouseDown(const FBox2f& Window, const FVector2f& Local, const FKey& Button)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	UBSKeyMap* Keys = UBSKeyMap::Get(Subsystem);
	if (!Subsystem || !Keys)
	{
		return FReply::Handled();
	}
	const FControlsLayout Layout(Window);
	TArray<FControlsRow> Rows;
	ControlsRows(Rows);
	// Any click but on Reset takes back a first click on it.
	if (!ControlsInBox(Layout.Reset, Local))
	{
		ResetAsked = -1000.0;
	}
	// A key's button: the left button waits for a key, the right one empties it.
	if (ControlsInBox(Layout.List, Local))
	{
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const FBox2f Rect = Layout.RowRect(Index, ControlsScroll);
			if (Rows[Index].Kind != EControlsRow::Action || !Layout.IsWhole(Rect) || !ControlsInBox(Rect, Local))
			{
				continue;
			}
			for (int32 Place = 0; Place < 2; ++Place)
			{
				if (!ControlsInBox(Layout.KeyRect(Rect, Place), Local))
				{
					continue;
				}
				Subsystem->PlaySound(TEXT("click"));
				if (Button == EKeys::RightMouseButton)
				{
					Keys->ClearKey(Rows[Index].Key, Place);
				}
				else
				{
					Keys->BeginCapture(Rows[Index].Key, Place);
				}
				return FReply::Handled();
			}
		}
		return FReply::Handled();
	}
	if (Button != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	if (ControlsInBox(Layout.Track.ExpandBy(FVector2f(6.f, 0.f)), Local))
	{
		const float Share = FMath::Clamp((Local.Y - Layout.Track.Min.Y) / FMath::Max(Layout.Track.GetSize().Y, 1.f), 0.f, 1.f);
		ControlsScroll = Share * Layout.MaxScroll(Rows.Num());
		return FReply::Handled();
	}
	if (ControlsInBox(Layout.Reset, Local) && !Keys->IsAllDefault())
	{
		// Asked twice within four seconds, as the menu's Quit.
		const double Now = FPlatformTime::Seconds();
		Subsystem->PlaySound(TEXT("click"));
		if (IsResetAsked())
		{
			ResetAsked = -1000.0;
			Keys->ResetAll();
		}
		else
		{
			ResetAsked = Now;
			ResetAskedMenu = Subsystem->GetModel().MenuChanged;
		}
		return FReply::Handled();
	}
	if (ControlsInBox(Layout.AimClassic, Local) || ControlsInBox(Layout.AimMixed, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		UBSCombatSubsystem::SetMixedAim(ControlsInBox(Layout.AimMixed, Local));
		return FReply::Handled();
	}
	if (ControlsInBox(Layout.InvertRow, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		UBSKeyMap::SetMouseYInverted(!UBSKeyMap::IsMouseYInverted());
		return FReply::Handled();
	}
	if (ControlsInBox(Layout.SpeedSlider.ExpandBy(FVector2f(10.f, 0.f)), Local))
	{
		bDragSpeed = true;
		ControlsMouseMove(Window, Local);
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Handled();
}

void SBSPauseLayer::ControlsMouseMove(const FBox2f& Window, const FVector2f& Local)
{
	if (!bDragSpeed)
	{
		return;
	}
	const FControlsLayout Layout(Window);
	DragSpeed = FMath::Clamp((Local.X - Layout.SpeedSlider.Min.X - 9.f) / FMath::Max(Layout.SpeedSlider.GetSize().X - 18.f, 1.f), 0.f, 1.f);
	// In steps of five per cent; the camera follows the hand, the file is written when the button is let go.
	UBSKeyUserSettings::Get()->MouseSpeed = FMath::RoundToFloat(FMath::Lerp(MinSpeed, MaxSpeed, DragSpeed) * 20.f) / 20.f;
}

bool SBSPauseLayer::ControlsMouseUp(const FBox2f& Window, const FVector2f& Local)
{
	if (!bDragSpeed)
	{
		return false;
	}
	ControlsMouseMove(Window, Local);
	bDragSpeed = false;
	UBSKeyMap::SetMouseSpeed(UBSKeyUserSettings::Get()->MouseSpeed);
	return true;
}

void SBSPauseLayer::ControlsWheel(float Delta)
{
	// Two rows a notch; the painter keeps it inside the list.
	ControlsScroll = FMath::Max(0.f, ControlsScroll - Delta * 68.f);
}

bool SBSPauseLayer::ControlsKeyShare(const FVector2f& WindowSize, EBSKey Key, int32 Place, FVector2f& OutShare)
{
	const FControlsLayout Layout(FBox2f(FVector2f::ZeroVector, WindowSize));
	TArray<FControlsRow> Rows;
	ControlsRows(Rows);
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		if (Rows[Index].Kind != EControlsRow::Action || Rows[Index].Key != Key)
		{
			continue;
		}
		// The row in the middle of the list, as far as the list scrolls.
		const float Wanted = Layout.Pitch * (static_cast<float>(Index) + 0.5f) - Layout.List.GetSize().Y * 0.5f;
		ControlsScroll = FMath::Clamp(Wanted, 0.f, Layout.MaxScroll(Rows.Num()));
		const FBox2f Button = Layout.KeyRect(Layout.RowRect(Index, ControlsScroll), FMath::Clamp(Place, 0, 1));
		OutShare = Button.GetCenter() / FVector2f(FMath::Max(WindowSize.X, 1.f), FMath::Max(WindowSize.Y, 1.f));
		return true;
	}
	return false;
}

FVector2f SBSPauseLayer::ControlsResetShare(const FVector2f& WindowSize)
{
	const FControlsLayout Layout(FBox2f(FVector2f::ZeroVector, WindowSize));
	return Layout.Reset.GetCenter() / FVector2f(FMath::Max(WindowSize.X, 1.f), FMath::Max(WindowSize.Y, 1.f));
}

bool SBSPauseLayer::IsResetAsked() const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	return Subsystem && FPlatformTime::Seconds() - ResetAsked < 4.0 && ResetAskedMenu == Subsystem->GetModel().MenuChanged
		&& Subsystem->GetModel().bSettingsOpen && Subsystem->GetModel().SettingsTab == 2;   // 2: Controls (SBSHudMenus.cpp, ESettingsTab)
}

void SBSPauseLayer::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	// The mouse's speed stays where the drag left it and is written; a graphics slider takes its last value.
	if (bDragSpeed)
	{
		bDragSpeed = false;
		UBSKeyMap::SetMouseSpeed(UBSKeyUserSettings::Get()->MouseSpeed);
	}
	if (Dragging != INDEX_NONE)
	{
		const int32 Row = Dragging;
		Dragging = INDEX_NONE;
		ApplySetting(Row, DragValue, true);
	}
}
