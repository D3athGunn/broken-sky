// The secret demon's windows (task demon-001): the pentagram's question marks, the reward's choice and the red notice
// when all is ready. They read the demon's subsystem while they are painted; their buttons call it.

#include "SBSHud.h"
#include "BSDemonSettings.h"
#include "BSDemonSubsystem.h"
#include "BSText.h"
#include "BSUIBag.h"
#include "BSUISubsystem.h"
#include "BSUITypes.h"
#include "BrokenSky.h"
#include "GameFramework/Character.h"

namespace
{
	bool DemonInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}

	float DemonSaturate(float Value)
	{
		return FMath::Clamp(Value, 0.f, 1.f);
	}

	/** The question marks of the pentagram: rows of them, uneven, as if written by several hands. */
	const TCHAR* const RiddleRows[] = {
		TEXT("?   ? ? ?      ?"),
		TEXT("? ?      ? ? ?   ? ?"),
		TEXT("      ?    ? ?    ?"),
		TEXT("? ? ? ?      ?   ? ?"),
		TEXT("   ?      ? ? ?"),
	};
}

// ---------------------------------------------------------------------------------------------- the question marks

bool SBSDemonRiddleWindow::WantsPaint(const FBSUIModel& Model) const
{
	const UBSDemonSubsystem* Demon = Owner.IsValid() ? UBSDemonSubsystem::Get(Owner.Get()) : nullptr;
	return Model.bDemonOpen && Demon && Demon->IsRiddleOpen() && !Demon->IsChoiceOpen();
}

bool SBSDemonRiddleWindow::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return DemonInBox(Frame, Local);
}

void SBSDemonRiddleWindow::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	FBSUIStyle& Style = Paint.Style;
	const float Opening = DemonSaturate(static_cast<float>(Model.Now - Model.DemonChanged) / 0.16f);
	Paint.Alpha *= Opening;
	Paint.Origin = FVector2f(0.f, 12.f * (1.f - Opening) * (1.f - Opening));
	const FBSUITypeStyle& Marks = Style.Type(TEXT("banner.sub"));
	const float Rows = UE_ARRAY_COUNT(RiddleRows);
	const float Height = 76.f + Rows * (Marks.LinePx + 10.f) + 30.f + 42.f + 26.f;
	Frame = FBox2f(FVector2f::ZeroVector, FVector2f(Group.Size.X, FMath::Min(Height, Group.Size.Y)));
	BSUIPaintWindowFrame(Paint, Frame, TEXT("?"), Pointer);
	float Y = 76.f;
	const float Pulse = 0.75f + 0.25f * FMath::Sin(static_cast<float>(Model.Now) * 2.1f);
	for (int32 Row = 0; Row < UE_ARRAY_COUNT(RiddleRows); ++Row)
	{
		// (Not a text of the game: marks only, the same in every language.)
		const float Shade = Row % 2 == 0 ? 1.f : 0.72f;
		Paint.Text(FBSText::Raw(RiddleRows[Row]), Marks, FBox2f(FVector2f(24.f, Y), FVector2f(Group.Size.X - 24.f, Y + Marks.LinePx)),
			FLinearColor(0.95f, 0.22f * Shade, 0.12f * Shade, Pulse), EBSUIAlign::Centre, false);
		Y += Marks.LinePx + 10.f;
	}
	const float Foot = Frame.Max.Y - 66.f;
	LeaveButton = FBox2f(FVector2f(Group.Size.X * 0.5f - 100.f, Foot), FVector2f(Group.Size.X * 0.5f + 100.f, Foot + 42.f));
	BSUIPaintButton(Paint, LeaveButton, BSLOC("Close"), Pointer, true, false);
}

void SBSDemonRiddleWindow::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	UBSDemonSubsystem* Demon = Subsystem ? UBSDemonSubsystem::Get(Subsystem) : nullptr;
	if (Demon && (DemonInBox(BSUIWindowCloseButton(Frame), Local) || DemonInBox(LeaveButton, Local)))
	{
		Subsystem->PlaySound(TEXT("click"));
		Demon->CloseRiddle();
	}
}

// ---------------------------------------------------------------------------------------------- the reward's choice

bool SBSDemonChoiceWindow::WantsPaint(const FBSUIModel& Model) const
{
	const UBSDemonSubsystem* Demon = Owner.IsValid() ? UBSDemonSubsystem::Get(Owner.Get()) : nullptr;
	const bool bOpen = Model.bDemonOpen && Demon && Demon->IsChoiceOpen();
	if (!bOpen || (bChosen && FPlatformTime::Seconds() - ChosenAt > 3.0))
	{
		bChosen = false;
	}
	return bOpen;
}

bool SBSDemonChoiceWindow::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return DemonInBox(Frame, Local);
}

void SBSDemonChoiceWindow::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	UBSUISubsystem* Subsystem = Owner.Get();
	const UBSDemonSubsystem* Demon = Subsystem ? UBSDemonSubsystem::Get(Subsystem) : nullptr;
	const ACharacter* Hero = Subsystem ? Subsystem->GetHero() : nullptr;
	if (!Demon || !Hero)
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const float Opening = DemonSaturate(static_cast<float>(Model.Now - Model.DemonChanged) / 0.25f);
	Paint.Alpha *= Opening;
	Paint.Origin = FVector2f(0.f, 12.f * (1.f - Opening) * (1.f - Opening));
	const FName Items[2] = { Demon->WeaponFor(Hero), Demon->GetNecklace() };
	const FBSUIBag& Bag = Subsystem->GetBag();
	const FBSUITypeStyle& Read = Style.Type(TEXT("small"));
	const FBSUITypeStyle& Strong = Style.Type(TEXT("small.bold"));
	const FBSUITypeStyle& NameType = Style.Type(TEXT("body.bold"));
	const float Scale = Paint.GetScale();
	const float Left = 24.f;
	const float Gap = 16.f;
	const float CardWidth = (Group.Size.X - 2.f * Left - Gap) * 0.5f;
	const float TextWidth = CardWidth - 24.f;

	// Each card: the icon and the name, then the tooltip's own lines (items-001), each wrapped to the card.
	struct FCardRow
	{
		FString Text;
		FName Colour;
		bool bStrong = false;
		bool bSection = false;
	};
	TArray<FCardRow> Cards[2];
	FString Names[2];
	FName NameColours[2];
	FBSUITooltip Tips[2];
	float Tallest = 0.f;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FBSUIItem* Item = Bag.FindItem(Items[Index]);
		Names[Index] = Item ? Item->Name : Items[Index].ToString();
		NameColours[Index] = Item ? Item->QualityToken : FName(TEXT("ivory"));
		float Height = 12.f + 64.f + 10.f;
		if (Subsystem->BuildItemTooltipById(Items[Index], 1, Tips[Index]))
		{
			for (const FBSUITooltipLine& Line : Tips[Index].Lines)
			{
				if (Line.Silver >= 0)
				{
					continue;   // (the price: its coins are the tooltip's own, and nobody chooses by it)
				}
				TArray<FString> Wrapped;
				const FString Text = Line.Right.IsEmpty() ? FBSText::Tr(Line.Text) : FBSText::Tr(Line.Text) + TEXT("   ") + FBSText::Tr(Line.Right);
				FBSUIPaint::WrapText(Text, (Line.bStrong ? Strong : Read).Font, TextWidth, Scale, 0, Wrapped);
				for (int32 Row = 0; Row < Wrapped.Num(); ++Row)
				{
					FCardRow& Out = Cards[Index].AddDefaulted_GetRef();
					Out.Text = Wrapped[Row];
					Out.Colour = Line.ColorToken;
					Out.bStrong = Line.bStrong;
					Out.bSection = Line.bSection && Row == 0;
					Height += (Line.bStrong ? Strong : Read).LinePx + (Out.bSection ? 6.f : 0.f);
				}
			}
		}
		Tallest = FMath::Max(Tallest, Height + 12.f + 42.f + 12.f);
	}
	TArray<FString> Head;
	FBSUIPaint::WrapText(BSLOC("Take one of them. The other burns with the demon."), Read.Font, Group.Size.X - 2.f * Left, Scale, 0, Head);
	const float Top = 64.f + Head.Num() * Read.LinePx + 12.f;
	const float Height = FMath::Min(Group.Size.Y, Top + Tallest + 24.f);
	Frame = FBox2f(FVector2f::ZeroVector, FVector2f(Group.Size.X, Height));
	BSUIPaintWindowFrame(Paint, Frame, BSLOC("The demon's hoard"), Pointer);
	float HeadY = 62.f;
	for (const FString& Row : Head)
	{
		Paint.Text(Row, Read, FBox2f(FVector2f(Left, HeadY), FVector2f(Group.Size.X - Left, HeadY + Read.LinePx)), Style.Color(TEXT("ivory.dim")), EBSUIAlign::Left, false);
		HeadY += Read.LinePx;
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float X = Left + Index * (CardWidth + Gap);
		const FBox2f Card(FVector2f(X, Top), FVector2f(X + CardWidth, Top + Tallest));
		// (The tooltip's own plate: the lines have its colours, which a light plate made unreadable, 7 Dec 2026.)
		Paint.Piece(TEXT("plate_tooltip"), Card);
		const bool bHover = DemonInBox(Card, Pointer);
		if (bHover)
		{
			Paint.Outline(Card, 2.f, FLinearColor(0.95f, 0.25f, 0.12f, 0.9f));
		}
		const FBox2f Slot(FVector2f(X + 12.f, Top + 12.f), FVector2f(X + 76.f, Top + 76.f));
		const FBSUIItem* Item = Bag.FindItem(Items[Index]);
		Paint.Piece(TEXT("slot_normal"), Slot);
		Paint.Item(Item && !Item->Icon.IsNone() ? Item->Icon : FName(TEXT("icon_ui_bag")), Slot.ExpandBy(-3.f), NameColours[Index], Bag.IsWorn(Items[Index]));
		BSUIPaintItemQuality(Paint, Slot, NameColours[Index]);
		Paint.Piece(TEXT("slot_line"), Slot);
		TArray<FString> NameRows;
		FBSUIPaint::WrapText(Names[Index], NameType.Font, CardWidth - 100.f, Scale, 2, NameRows);
		float NameY = Top + 44.f - NameRows.Num() * NameType.LinePx * 0.5f;
		for (const FString& Row : NameRows)
		{
			Paint.Text(Row, NameType, FBox2f(FVector2f(X + 88.f, NameY), FVector2f(X + CardWidth - 10.f, NameY + NameType.LinePx)), Style.Color(NameColours[Index]), EBSUIAlign::Left, false);
			NameY += NameType.LinePx;
		}
		float Y = Top + 12.f + 64.f + 10.f;
		for (const FCardRow& Row : Cards[Index])
		{
			const FBSUITypeStyle& Type = Row.bStrong ? Strong : Read;
			Y += Row.bSection ? 6.f : 0.f;
			Paint.Text(Row.Text, Type, FBox2f(FVector2f(X + 12.f, Y), FVector2f(X + CardWidth - 8.f, Y + Type.LinePx)), Style.Color(Row.Colour), EBSUIAlign::Left, false);
			Y += Type.LinePx;
		}
		Buttons[Index] = FBox2f(FVector2f(X + 12.f, Card.Max.Y - 12.f - 42.f), FVector2f(Card.Max.X - 12.f, Card.Max.Y - 12.f));
		BSUIPaintButton(Paint, Buttons[Index], Index == 0 ? BSLOC("Take the weapon") : BSLOC("Take the necklace"), Pointer, !bChosen, true);
		if (DemonInBox(Slot, Pointer) && Tips[Index].Lines.Num() > 0)
		{
			FBSUITooltip Tip = Tips[Index];
			Tip.Key = FName(*FString::Printf(TEXT("demon_%d"), Index));
			Tip.Side = 2;
			Tip.Anchor = Paint.ToAbsolute(Slot);
			Subsystem->OfferTooltip(Tip);
		}
	}
}

void SBSDemonChoiceWindow::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	UBSDemonSubsystem* Demon = Subsystem ? UBSDemonSubsystem::Get(Subsystem) : nullptr;
	ACharacter* Hero = Subsystem ? Subsystem->GetHero() : nullptr;
	if (!Demon || !Hero || bChosen)
	{
		return;
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (DemonInBox(Buttons[Index], Local))
		{
			bChosen = true;   // (one click: the server's word closes the window)
			ChosenAt = FPlatformTime::Seconds();
			Subsystem->PlaySound(TEXT("click"));
			Demon->Choose(Hero, Index);
			return;
		}
	}
}

// ---------------------------------------------------------------------------------------------- the red notice

bool SBSDemonOmen::WantsPaint(const FBSUIModel& Model) const
{
	const UBSDemonSubsystem* Demon = Owner.IsValid() ? UBSDemonSubsystem::Get(Owner.Get()) : nullptr;
	return Demon && FPlatformTime::Seconds() - Demon->GetOmenStart() < UBSDemonSettings::Get()->OmenSeconds;
}

void SBSDemonOmen::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(Owner.Get());
	if (!Demon)
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const float Seconds = UBSDemonSettings::Get()->OmenSeconds;
	const float Elapsed = static_cast<float>(FPlatformTime::Seconds() - Demon->GetOmenStart());
	const float Alpha = DemonSaturate(Elapsed / 0.8f) * (1.f - DemonSaturate((Elapsed - (Seconds - 1.4f)) / 1.4f));
	// Big blood-red capitals that breathe, a dark plate and a red haze behind them: no other line of the game looks so.
	const FBSUITypeStyle Type = Style.Outlined(Style.Scaled(Style.Type(TEXT("banner.level")), 0.8f), 2);
	const float Width = FMath::Max(Group.Size.X, 1200.f);
	const float Left = (Group.Size.X - Width) * 0.5f;
	const FBox2f Rect(FVector2f(Left, 44.f), FVector2f(Left + Width, 44.f + Type.LinePx));
	const float Breath = 0.85f + 0.15f * FMath::Sin(Elapsed * 3.2f);
	const FVector2f Middle = Rect.GetCenter();
	const FBox2f Core(Middle - FVector2f(380.f, Type.LinePx * 0.45f), Middle + FVector2f(380.f, Type.LinePx * 0.45f));
	Paint.SoftPlate(Core, FVector2f(60.f, 24.f), Style.Color(TEXT("cloak.950"), 0.75f * Alpha));
	Paint.SoftPlate(Core, FVector2f(120.f, 40.f), FLinearColor(0.55f, 0.02f, 0.0f, 0.35f * Alpha * Breath), false);
	Paint.Text(UBSDemonSubsystem::OmenText(), Type, Rect, FLinearColor(1.f, 0.14f * Breath, 0.06f, Alpha), EBSUIAlign::Centre, false);
}
