// The guild ledger's window: what BSUIGuild.cpp keeps, painted and clicked.

#include "SBSHud.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"

namespace
{
	bool GuildInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X <= Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y <= Rect.Max.Y;
	}

	const float GuildRowsTop = 100.f;
	const float GuildRowPitch = 34.f;
}

bool SBSGuildWindow::WantsPaint(const FBSUIModel& Model) const
{
	return Model.bGuildOpen;
}

bool SBSGuildWindow::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return GuildInBox(FBox2f(FVector2f::ZeroVector, Group.Size), Local);
}

void SBSGuildWindow::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	if (!Model.bGuildOpen)
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const float Opening = FMath::Clamp(static_cast<float>(Model.Now - Model.GuildChanged) / 0.16f, 0.f, 1.f);
	Paint.Alpha *= Opening;
	Paint.Origin = FVector2f(0.f, 12.f * (1.f - Opening) * (1.f - Opening));

	const FBox2f Frame(FVector2f::ZeroVector, Group.Size);
	BSUIPaintWindowFrame(Paint, Frame, BSLOC("The guild ledger"), Pointer);
	const float Left = 28.f;
	const float Right = Group.Size.X - 28.f;
	const bool bMember = !Model.GuildCurrent.IsEmpty();
	const UBSUISubsystem* Subsystem = Owner.Get();
	const int32 Ask = Subsystem ? Subsystem->GetGuildAsk() : 0;
	Paint.Text(bMember ? BSFMT("You stand under the banner of {Guild}.", { TEXT("Guild"), Model.GuildCurrent })
		: Model.bGuildMayJoin ? FString(BSLOC("Choose a guild to join, or found your own below.")) : FString(BSLOC("The guilds of the ledger.")),
		Style.Type(TEXT("small")), FBox2f(FVector2f(Left, 66.f), FVector2f(Right, 86.f)), Style.Color(bMember ? TEXT("thread.300") : TEXT("ivory.dim")), EBSUIAlign::Left);
	// A few rows of words under the buttons: what the book says (where the quest is, the wait, what went wrong). As many
	// rows as stand free down to the Close button, never fewer than asked: a longer sentence (another language) keeps
	// the giver and the place instead of losing its end.
	const float WordsBottom = Group.Size.Y - 64.f - 4.f;
	auto Words = [&Paint, &Style, Left, Right, WordsBottom](const FString& Text, float Top, int32 MostRows, const FLinearColor& Color)
	{
		const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
		const int32 Room = Small.LinePx > 0.f ? FMath::FloorToInt32((WordsBottom - Top) / Small.LinePx) : MostRows;
		TArray<FString> Lines;
		FBSUIPaint::WrapText(Text, Small.Font, Right - Left, Paint.GetScale(), FMath::Max(MostRows, Room), Lines);
		for (const FString& Line : Lines)
		{
			Paint.Text(FBSText::Raw(Line), Small, FBox2f(FVector2f(Left, Top), FVector2f(Right, Top + Small.LinePx)), Color, EBSUIAlign::Left, false);
			Top += Small.LinePx;
		}
	};

	// The guilds: two colours, the name, how many, the motto.
	Rows.Reset();
	float Y = GuildRowsTop;
	for (int32 Index = 0; Index < Model.GuildRows.Num() && Index < 10; ++Index)
	{
		const FBSUIGuildRow& Guild = Model.GuildRows[Index];
		const FBox2f Row(FVector2f(Left - 8.f, Y), FVector2f(Right + 8.f, Y + GuildRowPitch - 1.f));
		Rows.Add(Row);
		const bool bHover = !Guild.bCurrent && GuildInBox(Row, Pointer);   // any guild but his own can be chosen
		if (Guild.bCurrent || Index == Model.GuildSelected)
		{
			Paint.Piece(TEXT("plate_row_selected"), Row);
		}
		else if (bHover)
		{
			Paint.Piece(TEXT("plate_row_hover"), Row);
		}
		const FBox2f Swatch(FVector2f(Left, Y + 7.f), FVector2f(Left + 20.f, Y + 27.f));
		if (Guild.bColours)
		{
			Paint.Fill(Swatch, Guild.Main);
			Paint.Fill(FBox2f(FVector2f(Swatch.Min.X, Swatch.Max.Y - 6.f), Swatch.Max), Guild.Trim);
		}
		else
		{
			Paint.Fill(Swatch, Style.Color(TEXT("ivory.faint")));
		}
		Paint.Outline(Swatch, 1.f, Style.Color(TEXT("thread.400")));
		const FString Members = BSFMT("{Count} {Count}|plural(one=member,other=members)", FBSArg::Count(TEXT("Count"), Guild.Members));
		Paint.Text(Members, Style.Type(TEXT("small")), FBox2f(FVector2f(Right - 96.f, Y + 1.f), FVector2f(Right, Y + 17.f)), Style.Color(TEXT("ivory.dim")), EBSUIAlign::Right);
		Paint.Text(Guild.Name, Style.Type(TEXT("small.bold")), FBox2f(FVector2f(Left + 30.f, Y + 1.f), FVector2f(Right - 100.f, Y + 17.f)), Style.Color(Guild.bCurrent ? TEXT("thread.300") : TEXT("ivory")), EBSUIAlign::Left);
		Paint.Text(Guild.Motto, Style.Type(TEXT("small")), FBox2f(FVector2f(Left + 30.f, Y + 16.f), FVector2f(Right, Y + 32.f)), Style.Color(TEXT("ivory.dim")), EBSUIAlign::Left);
		Y += GuildRowPitch;
	}

	const float Foot = Group.Size.Y - 64.f;
	LeaveButton = FBox2f(FVector2f(Group.Size.X * 0.5f - 96.f, Foot), FVector2f(Group.Size.X * 0.5f + 96.f, Foot + 42.f));
	// Join (or a member's switch) stands right under the guilds it joins.
	const float JoinTop = GuildRowsTop + GuildRowPitch * 10.f + 6.f;
	JoinButton = FBox2f(FVector2f(Left, JoinTop), FVector2f(Right, JoinTop + 34.f));
	const bool bChosen = Model.GuildRows.IsValidIndex(Model.GuildSelected) && !Model.GuildRows[Model.GuildSelected].bCurrent;
	const FString Chosen = bChosen ? Model.GuildRows[Model.GuildSelected].Name : FString();
	if (bMember)
	{
		// In a guild: his own row is lit, any other can be chosen to switch to, and his guild can be left. Both ask
		// twice: the first click makes the button say what the second will do (the rules of task items-001).
		Field = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
		FoundButton = Field;
		const bool bSwitch = bChosen && Model.bGuildMayJoin;
		BSUIPaintButton(Paint, JoinButton, Ask == 2 && bChosen ? BSFMT("Click again to switch to {Guild}", { TEXT("Guild"), Chosen })
			: bChosen ? BSFMT("Switch to {Guild}", { TEXT("Guild"), Chosen }) : FString(BSLOC("Choose a guild to switch to")), Pointer, bSwitch, bSwitch);
		QuitGuildButton = FBox2f(FVector2f(Left, JoinTop + 42.f), FVector2f(Right, JoinTop + 76.f));
		BSUIPaintButton(Paint, QuitGuildButton, Ask == 1 ? BSFMT("Click again to leave {Guild}", { TEXT("Guild"), Model.GuildCurrent }) : FString(BSLOC("Leave guild")),
			Pointer, true, false);
		const float Below = JoinTop + 82.f;
		if (!Model.GuildError.IsEmpty())
		{
			Words(Model.GuildError, Below, 2, Style.Color(TEXT("rune.amber")));
		}
		else if (Ask == 1)
		{
			Words(BSLOC("You will stand under no banner, and for a short while you cannot sign the book again."), Below, 2, Style.Color(TEXT("ivory")));
		}
		else if (!Model.bGuildMayJoin && !Model.GuildGate.IsEmpty())
		{
			Words(Model.GuildGate, Below, 2, Style.Color(TEXT("ivory.dim")));
		}
		BSUIPaintButton(Paint, LeaveButton, BSLOC("Close"), Pointer, true, false);
		return;
	}
	QuitGuildButton = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
	const bool bJoin = bChosen && Model.bGuildMayJoin;
	BSUIPaintButton(Paint, JoinButton, bChosen ? BSFMT("Join {Guild}", { TEXT("Guild"), Chosen }) : FString(BSLOC("Join the chosen guild")), Pointer, bJoin, bJoin);

	// Under a line, a guild of his own: its name, and Found.
	const float Rule = JoinTop + 44.f;
	Paint.Fill(FBox2f(FVector2f(Left, Rule), FVector2f(Right, Rule + 1.f)), Style.Color(TEXT("thread.400")));
	if (!Model.bGuildMayJoin)
	{
		// Not yet (game rule: joining opens with the guild quest), or not again so soon: no field and no Found, and the
		// book says where the quest is to be had, or how long he still waits.
		Field = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
		FoundButton = Field;
		Words(!Model.GuildError.IsEmpty() ? Model.GuildError : Model.GuildGate, Rule + 10.f, 3, Style.Color(!Model.GuildError.IsEmpty() ? TEXT("rune.amber") : TEXT("ivory")));
		BSUIPaintButton(Paint, LeaveButton, BSLOC("Not now"), Pointer, true, false);
		return;
	}
	const float FieldTop = Rule + 8.f;
	Field = FBox2f(FVector2f(Left, FieldTop), FVector2f(Right - 110.f, FieldTop + 36.f));
	FoundButton = FBox2f(FVector2f(Right - 102.f, FieldTop), FVector2f(Right, FieldTop + 36.f));
	Paint.Piece(Model.bGuildNameFocus ? TEXT("input_focus") : TEXT("input_normal"), Field);
	float Width = 0.f;
	if (!Model.GuildName.IsEmpty())
	{
		Width = Paint.Text(Model.GuildName, Style.Type(TEXT("body")), FBox2f(FVector2f(Field.Min.X + 12.f, Field.Min.Y), FVector2f(Field.Max.X - 10.f, Field.Max.Y)), Style.Color(TEXT("ivory")), EBSUIAlign::Left);
	}
	else if (!Model.bGuildNameFocus)
	{
		Paint.Text(BSLOC("Or name a guild of your own"), Style.Type(TEXT("small")), FBox2f(FVector2f(Field.Min.X + 12.f, Field.Min.Y), FVector2f(Field.Max.X - 10.f, Field.Max.Y)), Style.Color(TEXT("ivory.faint")), EBSUIAlign::Left);
	}
	if (Model.bGuildNameFocus && FMath::Fmod(Model.Now, 1.0) < 0.55)
	{
		const float X = Field.Min.X + 13.f + Width + (Model.GuildName.IsEmpty() ? 0.f : 2.f);
		Paint.Fill(FBox2f(FVector2f(X, Field.Min.Y + 8.f), FVector2f(X + 1.5f, Field.Max.Y - 8.f)), Style.Color(TEXT("thread.300")));
	}
	// Found is lit only for a name the ledger would take.
	const bool bGoodName = Subsystem && Subsystem->GuildNameProblem(Model.GuildName).IsEmpty();
	BSUIPaintButton(Paint, FoundButton, BSLOC("Found"), Pointer, bGoodName, bGoodName);

	// What is wrong, in amber; else what the name needs.
	const FBox2f Line(FVector2f(Left, FieldTop + 38.f), FVector2f(Right, FieldTop + 54.f));
	if (!Model.GuildError.IsEmpty())
	{
		Paint.Text(Model.GuildError, Style.Type(TEXT("small.bold")), Line, Style.Color(TEXT("rune.amber")), EBSUIAlign::Left);
	}
	else
	{
		Paint.Text(BSLOC("Use 3 to 24 letters and spaces. Enter founds it."), Style.Type(TEXT("small")), Line, Style.Color(Model.bGuildNameFocus && !bGoodName ? TEXT("ivory") : TEXT("ivory.dim")), EBSUIAlign::Left);
	}
	BSUIPaintButton(Paint, LeaveButton, BSLOC("Not now"), Pointer, true, false);
}

FReply SBSGuildWindow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bTakeKeys = false;
	const FReply Reply = SBSHudPart::OnMouseButtonDown(MyGeometry, MouseEvent);
	if (bTakeKeys)
	{
		// The name's field was clicked: what is typed goes to it, and no key reaches the game meanwhile.
		return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::SetDirectly);
	}
	return Reply;
}

void SBSGuildWindow::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !Subsystem->GetModel().bGuildOpen)
	{
		return;
	}
	const FBSUIModel& Model = Subsystem->GetModel();
	if (GuildInBox(BSUIWindowCloseButton(FBox2f(FVector2f::ZeroVector, Group.Size)), Local) || GuildInBox(LeaveButton, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Subsystem->CloseGuild();
		return;
	}
	if (!Model.GuildCurrent.IsEmpty())
	{
		// A member: Leave guild, the switch to the chosen guild (each asks twice), or a guild chosen.
		if (GuildInBox(QuitGuildButton, Local))
		{
			Subsystem->PlaySound(TEXT("click"));
			Subsystem->LeaveGuild();
			return;
		}
		if (GuildInBox(JoinButton, Local))
		{
			Subsystem->PlaySound(TEXT("click"));
			Subsystem->SwitchGuild();
			return;
		}
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			if (GuildInBox(Rows[Index], Local))
			{
				Subsystem->PlaySound(TEXT("click"));
				Subsystem->SelectGuild(Index);
				return;
			}
		}
		return;
	}
	if (Model.bGuildMayJoin && GuildInBox(Field, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Subsystem->SetGuildNameFocus(true);
		bTakeKeys = true;
		return;
	}
	if (GuildInBox(FoundButton, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Subsystem->FoundGuild();
		return;
	}
	if (GuildInBox(JoinButton, Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Subsystem->JoinGuild();
		return;
	}
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		if (GuildInBox(Rows[Index], Local))
		{
			Subsystem->PlaySound(TEXT("click"));
			Subsystem->SelectGuild(Index);
			return;
		}
	}
	// Anywhere else in the window: the field lets the keys go.
	Subsystem->SetGuildNameFocus(false);
}

FReply SBSGuildWindow::OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !Subsystem->GetModel().bGuildOpen || !Subsystem->GetModel().bGuildNameFocus)
	{
		return FReply::Unhandled();
	}
	const TCHAR Character = InCharacterEvent.GetCharacter();
	if (Character == TEXT(' ') || FChar::IsAlpha(Character))
	{
		Subsystem->TypeGuildName(Character);
	}
	return FReply::Handled();
}

FReply SBSGuildWindow::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !Subsystem->GetModel().bGuildOpen || !Subsystem->GetModel().bGuildNameFocus)
	{
		return FReply::Unhandled();
	}
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::BackSpace)
	{
		Subsystem->EraseGuildName();
	}
	else if (Key == EKeys::Enter)
	{
		Subsystem->FoundGuild();
	}
	else if (Key == EKeys::Escape)
	{
		// Out of the field first; a second Escape closes the window.
		Subsystem->SetGuildNameFocus(false);
	}
	// Every key while the name is typed is the field's: none walks the hero or opens a window.
	return FReply::Handled();
}

void SBSGuildWindow::OnFocusLost(const FFocusEvent& InFocusEvent)
{
	if (UBSUISubsystem* Subsystem = Owner.Get(); Subsystem && Subsystem->GetModel().bGuildNameFocus)
	{
		Subsystem->SetGuildNameFocus(false, false);   // the focus is on its way elsewhere (the chat's line): it is not called back
	}
}
