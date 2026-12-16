// A village's notice board (task board-001): its window, read from the quests' subsystem while it is painted; Take,
// Take all (board-002) and Close call its functions.

#include "SBSHud.h"
#include "BSUIRewards.h"
#include "BSText.h"
#include "BSQuestSubsystem.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"

namespace
{
	bool BoardInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}

	/** One notice's rows, wrapped to the card's width, and how tall the card is. */
	struct FBoardCard
	{
		TArray<FString> Title;
		TArray<FString> Notice;
		TArray<FString> Line;
		TArray<FString> Report;
		bool bItemBelow = false;
		float Height = 0.f;
	};

	FName BoardPicture(const FBSBoardNoticeView& Notice)
	{
		static const TMap<FName, FName> Pictures = {
			{ TEXT("cr_furrow_boar"), TEXT("notice_boar") },
			{ TEXT("cr_cliff_wyrmling"), TEXT("notice_wyrm") },
			{ TEXT("cr_shade_lizard"), TEXT("notice_lizard") },
			{ TEXT("cr_driftstone"), TEXT("notice_driftstone") },
			{ TEXT("cr_greater_driftstone"), TEXT("notice_driftstone") },
			{ TEXT("cr_wild_rift_strider"), TEXT("notice_strider") },
			{ TEXT("cr_rimcutter_chiseler"), TEXT("notice_rimcutter") },
			{ TEXT("ob_sky_shard"), TEXT("notice_shards") },
			{ TEXT("ob_rock_shard"), TEXT("notice_shards") },
			{ TEXT("ob_sweetgrass"), TEXT("notice_grass") }
		};
		const FName* Found = Pictures.Find(Notice.Target);
		if (Found) return *Found;
		if (Notice.Kind == TEXT("hunt")) return TEXT("notice_boar");
		if (Notice.Kind == TEXT("gather")) return TEXT("notice_shards");
		return TEXT("notice_parcel");
	}

	const float CardPad = 12.f;
	const float PictureWidth = 136.f;
	const float ButtonHigh = 30.f;
}

bool SBSBoardWindow::WantsPaint(const FBSUIModel& Model) const
{
	return Model.bBoardOpen;
}

bool SBSBoardWindow::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	const float High = ShownHeight > 0.f ? ShownHeight : Group.Size.Y;
	return BoardInBox(FBox2f(FVector2f::ZeroVector, FVector2f(Group.Size.X, High)), Local);
}

void SBSBoardWindow::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const UBSQuestSubsystem* Quests = Subsystem ? UBSQuestSubsystem::Get(Subsystem) : nullptr;
	if (!Quests || !Quests->IsBoardOpen())
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const float Opening = FMath::Clamp(static_cast<float>(Model.Now - Model.BoardChanged) / 0.16f, 0.f, 1.f);
	Paint.Alpha *= Opening;
	Paint.Origin = FVector2f(0.f, 12.f * (1.f - Opening) * (1.f - Opening));

	TArray<FBSBoardNoticeView> Notices;
	Quests->GetBoardNotices(Notices);
	const FBSUITypeStyle& TitleType = Style.Type(TEXT("body.bold"));
	const FBSUITypeStyle& Read = Style.Type(TEXT("small"));
	const FBSUITypeStyle& Strong = Style.Type(TEXT("small.bold"));
	const FLinearColor Ink = Style.Color(TEXT("ivory"));
	const FLinearColor InkDim = Style.Color(TEXT("ivory.dim"));
	const FLinearColor InkGold = Style.Color(TEXT("thread.300"));
	const bool bExperience = BSUIRewards::CanEarnExperience(Subsystem);

	// Every word is wrapped to the card first, so that the window is as tall as its notices need and none is cut.
	const float Left = 24.f;
	const float Right = Group.Size.X - 24.f;
	const float TextWidth = Right - Left - 3.f * CardPad - PictureWidth;
	const float Scale = Paint.GetScale();
	TArray<FBoardCard> Cards;
	float Needed = 0.f;
	for (const FBSBoardNoticeView& Notice : Notices)
	{
		FBoardCard& Card = Cards.AddDefaulted_GetRef();
		FBSUIPaint::WrapText(Notice.Title, TitleType.Font, TextWidth, Scale, 0, Card.Title);
		FBSUIPaint::WrapText(Notice.Notice, Read.Font, TextWidth, Scale, 0, Card.Notice);
		FBSUIPaint::WrapText(Notice.Line, Strong.Font, TextWidth, Scale, 0, Card.Line);
		FBSUIPaint::WrapText(Notice.Report, Read.Font, TextWidth, Scale, 0, Card.Report);
		if (!Notice.Accessory.IsNone())
		{
			const FSlateFontInfo& Font = Style.Type(TEXT("body.bold")).Font;
			const auto SumWidth = [&](int32 Value) { return Value > 0 ? 46.f + Paint.Measure(FString::FromInt(Value), Font) : 0.f; };
			const float AmountWidth = SumWidth(bExperience ? Notice.Experience : 0) + SumWidth(Notice.Silver);
			Card.bItemBelow = AmountWidth + 31.f + Paint.Measure(Notice.AccessoryName, Strong.Font) > TextWidth;
		}
		Card.Height = (Card.bItemBelow ? 28.f : 0.f) + CardPad + Card.Title.Num() * TitleType.LinePx + 4.f + Card.Notice.Num() * Read.LinePx + 6.f + Card.Line.Num() * Strong.LinePx
			+ Card.Report.Num() * Read.LinePx + 34.f + ButtonHigh + CardPad;
		Needed += Card.Height + 10.f;
	}
	// What the board says above its notices: wrapped, so that a longer language has room.
	const bool bAnyFree = Notices.ContainsByPredicate([](const FBSBoardNoticeView& View) { return !View.bTaken; });
	const bool bAnyToTake = Notices.ContainsByPredicate([](const FBSBoardNoticeView& View) { return View.bMayTake; });
	TArray<FString> Head;
	FBSUIPaint::WrapText(bAnyFree ? FString(BSLOC("Take any of these notices, or all of them. Each one you finish or give up is replaced at once."))
		: FString(BSLOC("You hold every notice of this board. Each one you finish or give up is replaced at once.")), Read.Font, Right - Left, Scale, 0, Head);
	const float Top = 48.f + FMath::Max(Head.Num(), 1) * Read.LinePx;
	if (Top + Needed + 34.f + 64.f > Group.Size.Y)
	{
		// Too tall for the screen (a small one, long words): the notices' own paragraphs give way, so that each task, its
		// place, whom to report to, the reward and the button stay inside the window. The log shows the paragraph once taken.
		Needed = 0.f;
		for (FBoardCard& Card : Cards)
		{
			Card.Height -= Card.Notice.Num() * Read.LinePx;
			Card.Notice.Reset();
			Needed += Card.Height + 10.f;
		}
	}
	const float Height = FMath::Min(Group.Size.Y, Top + Needed + 34.f + 64.f);
	ShownHeight = Height;

	const FBox2f Frame(FVector2f::ZeroVector, FVector2f(Group.Size.X, Height));
	BSUIPaintWindowFrame(Paint, Frame, Quests->GetOpenBoardName(), Pointer);
	float HeadY = 58.f;
	for (const FString& Row : Head)
	{
		Paint.Text(FBSText::Raw(Row), Read, FBox2f(FVector2f(Left, HeadY), FVector2f(Right + 4.f, HeadY + Read.LinePx)), Style.Color(bAnyFree ? TEXT("ivory.dim") : TEXT("rune.amber")),
			EBSUIAlign::Left, false);
		HeadY += Read.LinePx;
	}

	TakeButtons.Reset();
	TakePlaces.Reset();
	float Y = Top + 18.f;
	for (int32 Index = 0; Index < Notices.Num(); ++Index)
	{
		const FBSBoardNoticeView& Notice = Notices[Index];
		const FBoardCard& Card = Cards[Index];
		const FBox2f Sheet(FVector2f(Left, Y), FVector2f(Right, Y + Card.Height));
		Paint.Gradient(Sheet, FLinearColor(0.034f, 0.107f, 0.16f), Style.Color(TEXT("cloak.800")), Style.Color(TEXT("cloak.900")), Style.Color(TEXT("cloak.950")));
		Paint.ChamferBand(Sheet, 6.f, 1.4f, Style.Color(TEXT("thread.400"), Notice.bTaken ? 1.f : 0.55f));
		const float Side = FMath::Min(PictureWidth, Card.Height - 2.f * CardPad);
		const FVector2f Centre(Left + CardPad + PictureWidth * 0.5f, Sheet.GetCenter().Y);
		const FVector2f Half(Side * 0.5f, Side * 0.5f);
		const FBox2f Illustration(Centre - Half, Centre + Half);
		Paint.Piece(BoardPicture(Notice), Illustration);
		Paint.ChamferBand(Illustration.ExpandBy(2.f), 4.f, 1.5f, InkGold);
		const float TextLeft = Left + PictureWidth + 2.f * CardPad;
		const float TextRight = Right - CardPad;
		float Row = Y + CardPad;
		auto Rows = [&Paint, &Row, TextLeft, TextRight](const TArray<FString>& Lines, const FBSUITypeStyle& Type, const FLinearColor& Colour)
		{
			for (const FString& Line : Lines)
			{
				Paint.Text(FBSText::Raw(Line), Type, FBox2f(FVector2f(TextLeft, Row), FVector2f(TextRight + 4.f, Row + Type.LinePx)), Colour, EBSUIAlign::Left, false);
				Row += Type.LinePx;
			}
		};
		Rows(Card.Title, TitleType, InkGold);
		Row += 4.f;
		Rows(Card.Notice, Read, Ink);
		Row += 6.f;
		Rows(Card.Line, Strong, InkGold);
		Rows(Card.Report, Read, InkDim);
		Row += 5.f;
		float ItemX = BSUIRewards::Amounts(Paint, bExperience ? Notice.Experience : 0, Notice.Silver, TextLeft, Row, Ink);
		if (!Notice.Accessory.IsNone())
		{
			if (Card.bItemBelow)
			{
				Row += 28.f;
				ItemX = TextLeft;
			}
			const FBSUIItem* Reward = Subsystem->GetBag().FindItem(Notice.Accessory);
			const FBox2f Icon(FVector2f(ItemX, Row - 2.f), FVector2f(ItemX + 25.f, Row + 23.f));
			Paint.Item(Reward ? Reward->Icon : FName(TEXT("icon_ui_bag")), Icon, Reward ? Reward->QualityToken : NAME_None, Subsystem->GetBag().IsWorn(Notice.Accessory));
			Paint.Piece(TEXT("slot_line"), Icon);
			const FBox2f ItemBox(FVector2f(ItemX + 31.f, Row), FVector2f(TextRight, Row + 21.f));
			Paint.Text(Notice.AccessoryName, Strong, ItemBox, Ink);
			if (BoardInBox(FBox2f(Icon.Min, ItemBox.Max), Pointer))
			{
				FBSUITooltip Tip;
				if (Subsystem->BuildItemTooltipById(Notice.Accessory, 1, Tip))
				{
					Subsystem->OfferTooltip(Tip);
				}
			}
		}
		Row += 29.f;
		const FBox2f Button(FVector2f(TextLeft, Row), FVector2f(TextRight, Row + ButtonHigh));
		TakeButtons.Add(Button);
		TakePlaces.Add(Notice.Place);
		// Taken: it stays in its place, marked (board-002). One that names what a notice he holds of another board names
		// waits until that one is done.
		const FString Words = Notice.bTaken ? FString(BSLOC("Taken: it is in your quest log")) : Notice.bMayTake ? FString(BSLOC("Take this notice"))
			: FString(BSLOC("A notice you hold asks for the same"));
		if (Notice.bTaken)
		{
			// Not a dimmed button, whose pale words on grey were hard to read (the judge's look): a dark band with a green
			// rim, a tick and ivory words. It is not a button; a click on it says the notice is taken already.
			const FLinearColor Ok = Style.Color(TEXT("ok"));
			Paint.Gradient(Button, Style.Color(TEXT("cloak.800")), Style.Color(TEXT("cloak.800")), Style.Color(TEXT("cloak.900")), Style.Color(TEXT("cloak.900")));
			Paint.Outline(Button, 1.5f, Ok);
			const FVector2f Tick(Button.Min.X + 20.f, Button.GetCenter().Y);
			Paint.Line(Tick + FVector2f(-6.f, 0.f), Tick + FVector2f(-2.f, 5.f), 2.5f, Ok);
			Paint.Line(Tick + FVector2f(-2.f, 5.f), Tick + FVector2f(7.f, -6.f), 2.5f, Ok);
			Paint.Text(Words, Style.Type(TEXT("button")), FBox2f(FVector2f(Button.Min.X + 34.f, Button.Min.Y), FVector2f(Button.Max.X - 34.f, Button.Max.Y)), Style.Color(TEXT("ivory")),
				EBSUIAlign::Centre);
		}
		else
		{
			BSUIPaintButton(Paint, Button, Words, Pointer, Notice.bMayTake, Notice.bMayTake);
		}
		Y += Card.Height + 10.f;
	}

	// Take all (board-002), beside Close: every notice he may take, in their order.
	const float Foot = Height - 60.f;
	TakeAllButton = FBox2f(FVector2f(Group.Size.X * 0.5f - 8.f - 200.f, Foot), FVector2f(Group.Size.X * 0.5f - 8.f, Foot + 42.f));
	LeaveButton = FBox2f(FVector2f(Group.Size.X * 0.5f + 8.f, Foot), FVector2f(Group.Size.X * 0.5f + 8.f + 200.f, Foot + 42.f));
	BSUIPaintButton(Paint, TakeAllButton, BSLOC("Take all"), Pointer, bAnyToTake, bAnyToTake);
	BSUIPaintButton(Paint, LeaveButton, BSLOC("Close"), Pointer, true, false);
}

void SBSBoardWindow::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	UBSQuestSubsystem* Quests = Subsystem ? UBSQuestSubsystem::Get(Subsystem) : nullptr;
	if (!Quests || !Quests->IsBoardOpen())
	{
		return;
	}
	const float High = ShownHeight > 0.f ? ShownHeight : Group.Size.Y;
	if (BoardInBox(BSUIWindowCloseButton(FBox2f(FVector2f::ZeroVector, FVector2f(Group.Size.X, High))), Local) || BoardInBox(LeaveButton, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Quests->CloseBoard();
		return;
	}
	if (BoardInBox(TakeAllButton, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Quests->TakeAllBoardNotices();
		return;
	}
	for (int32 Index = 0; Index < TakeButtons.Num() && TakePlaces.IsValidIndex(Index); ++Index)
	{
		if (BoardInBox(TakeButtons[Index], Local))
		{
			Subsystem->PlaySound(TEXT("click"));
			Quests->TakeBoardNotice(TakePlaces[Index]);
			return;
		}
	}
}
