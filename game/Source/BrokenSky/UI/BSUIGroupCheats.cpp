// Test commands for the player's side of a group (UBSUIGroupPanel), for the online tests (Tools/Tests/online_group_ui_*).
// They click as a player does, through Slate, on what the last frame drew; a click that finds nothing, and a check that
// fails, is an Error line. Console commands, and the whole file is left out of a public build.
//
//   BSUIGroupRight <name>                the right mouse button on the breast of the hero of that name, in the world
//   BSUIGroupFrame <name or number> [left]   the right (or left) mouse button on that member's frame (the first is 1)
//   BSUIGroupPick <invite|join|remove|leave|none> [right|2|gone]  the left (or right) button on that row of the open menu;
//                                        with a 2 a double click, whose second press the world must not get; with "gone" the
//                                        same, and the menu closes by itself between the two presses (its member has left)
//   BSUIGroupAnswer <accept|decline> [2]   the left button on that button of the window in the middle; with a 2 a double
//                                        click, whose second press comes when the next question may stand there
//   BSUIGroupTab                         the left button on the chat's Group tab (the chat is open)
//   BSUIGroupExpect <what> <value>       check one thing:
//       menu     closed, or <name>:<rows joined by +>, as Vaenor:invite (a number for the name: whose frame that is)
//       rows     the same without the name: closed, or remove
//       typing   open or closed: is there a line being typed, with the keyboard on it
//       ask      none, or invite:<name>, or join:<name>: the question that stands in the middle
//       asks     how many questions wait, the one in the middle among them
//       at       <x>,<y>: a member's mark is there on the maps (within 5 m)
//       dots     how many marks of members the maps have;   frames   how many group frames
//       tab      general, combat or group;   channel   where a typed line goes: say, zone, party ...
//       line     a piece of a line that the Group tab holds, _ for a space;   noline   no line of the whole chat has that

#include "BSUIGroupPanel.h"

#if !BS_PUBLIC_BUILD

#include "Algo/Count.h"
#include "BSChatLines.h"
#include "BSMouseWatch.h"
#include "BSPartySubsystem.h"
#include "BSUIProjector.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "SBSHud.h"

namespace
{
	/** A press now and the release a moment later, as a hand does it: the world hears its buttons on the next frame. */
	void GroupCheatRightClick(const UWorld* World, const FVector2f& Absolute)
	{
		const FKey Button = EKeys::RightMouseButton;
		FSlateApplication::Get().ProcessMouseButtonDownEvent(nullptr, FPointerEvent(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>({ Button }), Button, 0.f, FModifierKeysState()));
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Absolute, Button]()
		{
			FSlateApplication::Get().ProcessMouseButtonUpEvent(FPointerEvent(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>(), Button, 0.f, FModifierKeysState()));
		}), 0.1f, false);
	}

	bool GroupCheatClick(const FVector2f& Absolute, const FKey& Button)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FPointerEvent Down(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>({ Button }), Button, 0.f, FModifierKeysState());
		const bool bTaken = Slate.ProcessMouseButtonDownEvent(nullptr, Down);
		const FPointerEvent Up(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>(), Button, 0.f, FModifierKeysState());
		Slate.ProcessMouseButtonUpEvent(Up);
		return bTaken;
	}

	/** The second press of a double click with the left button, the way Windows sends it, and its release. The menu or the
	 *  window in the middle keeps it: the world, which takes hold of the mouse at a press, must not get it. */
	void GroupCheatSecondPress(const FVector2f& Absolute, const TCHAR* Command)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FKey Left = EKeys::LeftMouseButton;
		Slate.ProcessMouseButtonDoubleClickEvent(nullptr, FPointerEvent(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>({ Left }), Left, 0.f, FModifierKeysState()));
		const FString Holds = FBSMouseWatch::WhoHoldsTheMouse(Slate);
		Slate.ProcessMouseButtonUpEvent(FPointerEvent(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>(), Left, 0.f, FModifierKeysState()));
		if (Holds == TEXT("nobody"))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s: the double click's second press: yes, the world did not get it"), Command);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: the double click's second press: NO, %s took the mouse"), Command, *Holds);
		}
	}

	/** That widget is what the mouse meets there: not the world, nor anything that lies over it. */
	bool GroupCheatMeets(const FVector2f& Absolute, const TCHAR* Wanted, const TCHAR* Command)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FWidgetPath Path = Slate.LocateWindowUnderMouse(FVector2D(Absolute), Slate.GetInteractiveTopLevelWindows(), false);
		const FString Meets = Path.IsValid() ? Path.GetLastWidget()->GetTypeAsString() : FString(TEXT("nothing"));
		UE_CLOG(Meets != Wanted, LogBrokenSky, Error, TEXT("%s: NO, the mouse meets %s there"), Command, *Meets);
		return Meets == Wanted;
	}

	bool GroupCheatIsAsk(const FVector2f& Absolute)
	{
		return GroupCheatMeets(Absolute, TEXT("SBSGroupAsk"), TEXT("BSUIGroupAnswer"));
	}

	const TCHAR* GroupCheatRow(EBSUIGroupAct Act)
	{
		switch (Act)
		{
		case EBSUIGroupAct::Invite: return TEXT("invite");
		case EBSUIGroupAct::Join: return TEXT("join");
		case EBSUIGroupAct::Remove: return TEXT("remove");
		case EBSUIGroupAct::Leave: return TEXT("leave");
		default: return TEXT("none");
		}
	}
}

static void GroupRightNow(const UWorld* World, const FString& Name)
{
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(World);
	const APlayerController* Controller = (World ? World->GetFirstPlayerController() : nullptr);
	if (Interface && Interface->GetRoot().IsValid() && Controller)
	{
		const FBSUIProjector Project(Controller);
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			FBSUIUnitState Unit;
			FVector2D Pixel;
			if (!Interface->ReadUnit(*It, Unit) || !Unit.Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (!Project.ToScreen(It->GetActorLocation() + FVector(0.0, 0.0, 25.0), Pixel))
			{
				break;
			}
			GroupCheatRightClick(World, Interface->GetRoot()->PictureToAbsolute(FVector2f(Pixel)));
			UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupRight: %s at %.0f, %.0f of the picture"), *Unit.Name, Pixel.X, Pixel.Y);
			return;
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupRight %s: NO, he is not in the picture"), *Name);
}

static void GroupFrameNow(const UWorld* World, const FString& Name, bool bLeft)
{
	UBSUISubsystem* Interface = UBSUISubsystem::Get(World);
	const int32 Wanted = Interface && Name.IsNumeric() ? (Interface->GetModel().Party.IsValidIndex(FCString::Atoi(*Name) - 1) ? FCString::Atoi(*Name) - 1 : INDEX_NONE) : Interface ? Interface->GetModel().Party.IndexOfByPredicate([&Name](const FBSUIPartyMember& Member) { return Member.Unit.Name.Equals(Name, ESearchCase::IgnoreCase); }) : INDEX_NONE;
	if (Wanted != INDEX_NONE && Interface->GetRoot().IsValid())
	{
		static const FName Frames(TEXT("party"));
		TArray<SBSHudRoot::FPartRect> Rects;
		Interface->GetRoot()->GetPartRects(Rects);
		const SBSHudRoot::FPartRect* Rect = Rects.FindByPredicate([](const SBSHudRoot::FPartRect& Each) { return Each.Part == Frames; });
		const FBSUIGroup& Group = Interface->GetStyle().Group(Rect ? Rect->Group : NAME_None);
		// The middle of what answers to that frame, down the frames' middle line.
		float From = -1.f;
		float To = -1.f;
		for (int32 Step = 0; Rect && Step <= 400; ++Step)
		{
			const float Share = static_cast<float>(Step) / 400.f;
			if (BSUIPartyFrameAt(*Interface, Group, Group.Size * FVector2f(0.5f, Share)) == Wanted)
			{
				From = From < 0.f ? Share : From;
				To = Share;
			}
		}
		if (From >= 0.f)
		{
			const FVector2f Middle = Interface->GetRoot()->PictureToAbsolute(Rect->Sheet.Min + Rect->Sheet.GetSize() * FVector2f(0.5f, (From + To) * 0.5f));
			if (bLeft)
			{
				FSlateApplication& Slate = FSlateApplication::Get();
				const FWidgetPath Path = Slate.LocateWindowUnderMouse(FVector2D(Middle), Slate.GetInteractiveTopLevelWindows(), false);
				UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupFrame: the mouse meets %s there"), Path.IsValid() ? *Path.GetLastWidget()->GetTypeAsString() : TEXT("nothing"));
				GroupCheatClick(Middle, EKeys::LeftMouseButton);
			}
			else
			{
				GroupCheatRightClick(World, Middle);
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupFrame: %s, frame %d, from %.2f to %.2f of them"), *Name, Wanted + 1, From, To);
			return;
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupFrame %s: NO, he has no frame"), *Name);
}

/** For the record of one run: the menu's layer as the panel, the interface and Slate itself have it now. */
static void GroupCheatLayer(const UWorld* World, FVector2f Middle, const TCHAR* When)
{
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(World);
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(World);
	FSlateApplication& Slate = FSlateApplication::Get();
	const FWidgetPath Path = Slate.LocateWindowUnderMouse(FVector2D(Middle), Slate.GetInteractiveTopLevelWindows(), false);
	FString Layer(TEXT("not found"));
	for (TSharedPtr<SWidget> Up = Path.IsValid() ? Path.GetLastWidget().ToSharedPtr() : nullptr; Up.IsValid(); Up = Up->GetParentWidget())
	{
		FChildren* Children = Up->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const TSharedRef<SWidget> Each = Children->GetChildAt(Index);
			if (Each->GetType() == TEXT("SBSGroupMenu"))
			{
				Layer = Each->GetVisibility().ToString();
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupPick: %s, frame %llu: the panel holds it %d (mark %.2f s), the interface shows it %d, Slate has it %s, the mouse meets %s"), When,
		static_cast<unsigned long long>(GFrameCounter), Panel && Panel->HoldsMenu() ? 1 : 0, Panel ? Panel->SecondsSinceMenuPress() : -1.0,
		Interface && Interface->IsPartVisible(TEXT("group_menu")) ? 1 : 0, *Layer, Path.IsValid() ? *Path.GetLastWidget()->GetTypeAsString() : TEXT("nothing"));
}

static void GroupPickNow(const UWorld* World, const FString& Row, bool bRight, bool bTwice, bool bGone)
{
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(World);
	if (Panel && Panel->IsMenuOpen())
	{
		const TArray<FBSUIGroupRow>& Rows = Panel->GetMenu().Rows;
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			if (Row == GroupCheatRow(Rows[Index].Act) && Panel->DrawnRows.IsValidIndex(Index))
			{
				const FVector2f Middle = Panel->DrawnRows[Index].GetCenter();
				FSlateApplication& Slate = FSlateApplication::Get();
				const FWidgetPath Path = Slate.LocateWindowUnderMouse(FVector2D(Middle), Slate.GetInteractiveTopLevelWindows(), false);
				const FString Meets = Path.IsValid() ? Path.GetLastWidget()->GetTypeAsString() : FString(TEXT("nothing"));
				GroupCheatClick(Middle, bRight ? EKeys::RightMouseButton : EKeys::LeftMouseButton);
				UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupPick %s: the press met %s, frame %llu; the menu's mark of its own press is %.2f s old"), *Row, *Meets,
					static_cast<unsigned long long>(GFrameCounter), Panel->SecondsSinceMenuPress());
				if (bTwice || bGone)
				{
					FTimerHandle Handle;
					World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Middle, WeakPanel = MakeWeakObjectPtr(Panel)]()
					{
						const UBSUIGroupPanel* Now = WeakPanel.Get();
						const UBSUISubsystem* Interface = Now ? UBSUISubsystem::Get(Now) : nullptr;
						if (!Interface)
						{
							UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupPick: the double click's second press: NO, the interface has gone"));
							return;
						}
						if (!GroupCheatMeets(Middle, TEXT("SBSGroupMenu"), TEXT("BSUIGroupPick")))
						{
							return;
						}
						const AActor* Before = Interface->GetTarget();
						GroupCheatSecondPress(Middle, TEXT("BSUIGroupPick"));
						// (A press that the layer lets go on to what lies under it takes the menu's mark away: NoteMenuPress.)
						if (Now->SecondsSinceMenuPress() > 1.0 || Interface->GetTarget() != Before)
						{
							UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupPick: the double click's second press: NO, it went on to what lies under the menu"));
						}
						else
						{
							UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupPick: the double click's second press: yes, nothing under the menu got it"));
						}
					}), 0.3f, false);
				}
				if (bGone)
				{
					for (const float At : { 0.05f, 0.12f, 0.2f, 0.28f })
					{
						FTimerHandle Look;
						World->GetTimerManager().SetTimer(Look, FTimerDelegate::CreateLambda([WeakWorld = MakeWeakObjectPtr(World), Middle, At]()
						{
							if (const UWorld* Here = WeakWorld.Get())
							{
								GroupCheatLayer(Here, Middle, *FString::Printf(TEXT("%.2f s after the press"), At));
							}
						}), At, false);
					}
					// What the panel itself does when the one it is open on has gone (UBSUIGroupPanel::Look).
					FTimerHandle Handle;
					World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakPanel = MakeWeakObjectPtr(UBSUIGroupPanel::Get(World))]()
					{
						if (UBSUIGroupPanel* Now = WeakPanel.Get())
						{
							Now->CloseMenu();
						}
					}), 0.1f, false);
				}
				UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupPick %s: clicked%s"), *Row, bRight ? TEXT(" with the right button") : TEXT(""));
				return;
			}
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupPick %s: NO, no such row is drawn"), *Row);
}

static void GroupCheatSecondAnswer(const UWorld* World, TWeakObjectPtr<const UBSUIGroupPanel> WeakPanel, FVector2f Middle, int32 Index, int32 First, double Since, float Wait)
{
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakPanel, Middle, Index, First, Since]()
	{
		const UBSUIGroupPanel* Now = WeakPanel.Get();
		const UWorld* Here = Now ? Now->GetWorld() : nullptr;
		const bool bReady = Now && Now->GetCall() && Now->DrawnNumber != First && Now->DrawnNumber == Now->GetCall()->Number && Now->bDrawnReady && Now->DrawnButtons[Index].IsInside(Middle);
		if (!bReady && Here && Here->GetTimeSeconds() - Since < 0.85)
		{
			GroupCheatSecondAnswer(Here, WeakPanel, Middle, Index, First, Since, 0.05f);
		}
		else if (!bReady)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupAnswer: NO, the next question does not stand there ready for an answer"));
		}
		else if (GroupCheatIsAsk(Middle))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupAnswer: the second press, %.2f s after the first, on %s's question"), Here->GetTimeSeconds() - Since, *Now->GetCall()->Name);
			GroupCheatSecondPress(Middle, TEXT("BSUIGroupAnswer"));
		}
	}), Wait, false);
}

static void GroupAnswerNow(const UWorld* World, const FString& Button, bool bTwice)
{
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(World);
	const int32 Index = Button == TEXT("accept") ? 0 : Button == TEXT("decline") ? 1 : INDEX_NONE;
	const FBSNetPartyCall* Asked = Panel ? Panel->GetCall() : nullptr;
	if (Asked && Index != INDEX_NONE && Panel->DrawnButtons[Index].GetSize().X > 0.f)
	{
		const FBSNetPartyCall Call = *Asked;
		const FVector2f Middle = Panel->DrawnButtons[Index].GetCenter();
		if (!GroupCheatIsAsk(Middle))
		{
			return;
		}
		GroupCheatClick(Middle, EKeys::LeftMouseButton);
		if (bTwice)
		{
			// The second press of a double click, as late as Windows still calls it one: the next question is drawn by then and
			// its buttons answer again. It answers nothing, and the world does not get it. (With slow pictures the next question
			// comes later: the press waits for it, for as long as the window remembers the first one.)
			GroupCheatSecondAnswer(World, TWeakObjectPtr<const UBSUIGroupPanel>(Panel), Middle, Index, Call.Number, World->GetTimeSeconds(), 0.45f);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupAnswer %s: clicked%s, %s's question"), *Button, bTwice ? TEXT(" twice") : TEXT(""), *Call.Name);
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupAnswer %s: NO, the window is not drawn"), *Button);
}

static void GroupTabNow(const UWorld* World)
{
	UBSUISubsystem* Interface = UBSUISubsystem::Get(World);
	if (Interface && Interface->GetRoot().IsValid())
	{
		static const FName ChatPart(TEXT("chat"));
		TArray<SBSHudRoot::FPartRect> Rects;
		Interface->GetRoot()->GetPartRects(Rects);
		const SBSHudRoot::FPartRect* Rect = Rects.FindByPredicate([](const SBSHudRoot::FPartRect& Each) { return Each.Part == ChatPart; });
		const FBox2f Tab = Interface->GetChat().GroupTabRect;
		if (Rect && Tab.GetSize().X > 0.f)
		{
			const FVector2f Size = Interface->GetStyle().Group(Rect->Group).Size;
			GroupCheatClick(Interface->GetRoot()->PictureToAbsolute(Rect->Sheet.Min + Rect->Sheet.GetSize() * Tab.GetCenter() / Size), EKeys::LeftMouseButton);
			UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupTab: clicked"));
			return;
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupTab: NO, the tab is not drawn"));
}

static void GroupExpectNow(const UWorld* World, const FString& What, const FString& Value)
{
	UBSUISubsystem* Interface = UBSUISubsystem::Get(World);
	const UBSUIGroupPanel* Panel = UBSUIGroupPanel::Get(World);
	if (!Interface || !Panel)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupExpect %s %s: NO, there is no interface"), *What, *Value);
		return;
	}
	const FBSUIChatModel& Chat = Interface->GetChat();
	FString Is;
	if (What == TEXT("menu") && Value.Len() > 2 && FChar::IsDigit(Value[0]) && Value[1] == TEXT(':'))
	{
		const int32 Frame = FCString::Atoi(*Value) - 1;
		GroupExpectNow(World, What, (Interface->GetModel().Party.IsValidIndex(Frame) ? Interface->GetModel().Party[Frame].Unit.Name : FString(TEXT("nobody"))) + Value.Mid(1));
		return;
	}
	if (What == TEXT("menu") || What == TEXT("rows"))
	{
		Is = TEXT("closed");
		if (Panel->IsMenuOpen())
		{
			Is = What == TEXT("menu") ? Panel->GetMenu().Name + TEXT(":") : FString();
			for (int32 Index = 0; Index < Panel->GetMenu().Rows.Num(); ++Index)
			{
				Is += (Index > 0 ? FString(TEXT("+")) : FString()) + GroupCheatRow(Panel->GetMenu().Rows[Index].Act);
			}
		}
	}
	else if (What == TEXT("typing"))
	{
		const TSharedPtr<SBSChatWindow> Typed = Interface->GetRoot().IsValid() ? Interface->GetRoot()->GetChat() : nullptr;
		Is = Typed.IsValid() && Typed->IsInputOpen() && Typed->HasFocusedDescendants() ? TEXT("open") : TEXT("closed");
	}
	else if (What == TEXT("ask"))
	{
		const FBSNetPartyCall* Call = Interface->IsPartVisible(TEXT("group_ask")) ? Panel->GetCall() : nullptr;
		Is = Call ? (Call->bAsksToJoin ? TEXT("join:") : TEXT("invite:")) + Call->Name : FString(TEXT("none"));
	}
	else if (What == TEXT("asks"))
	{
		const UBSPartySubsystem* Parties = UBSPartySubsystem::Get(World);
		Is = FString::FromInt(Parties ? Parties->GetCalls().Num() : 0);
	}
	else if (What == TEXT("at"))
	{
		FString X;
		FString Y;
		Value.Split(TEXT(","), &X, &Y);
		const FVector2f Place(FCString::Atof(*X), FCString::Atof(*Y));
		Is = TEXT("not there");
		for (const FBSUIMinimapDot& Dot : Interface->GetModel().Dots)
		{
			if (Dot.Relation == EBSUnitRelation::Party)
			{
				Is = FVector2f::Distance(Dot.World, Place) < 500.f ? Value : Is == Value ? Is : Is + FString::Printf(TEXT(", one at %.0f,%.0f"), Dot.World.X, Dot.World.Y);
			}
		}
	}
	else if (What == TEXT("dots"))
	{
		Is = FString::FromInt(Algo::CountIf(Interface->GetModel().Dots, [](const FBSUIMinimapDot& Dot) { return Dot.Relation == EBSUnitRelation::Party; }));
	}
	else if (What == TEXT("frames"))
	{
		Is = FString::FromInt(Interface->GetModel().Party.Num());
	}
	else if (What == TEXT("tab"))
	{
		Is = Chat.GetTab() == EBSUIChatTab::Group ? TEXT("group") : Chat.GetTab() == EBSUIChatTab::Combat ? TEXT("combat") : TEXT("general");
	}
	else if (What == TEXT("channel"))
	{
		EBSChatChannel Wanted = EBSChatChannel::System;
		Is = FBSChatLineLibrary::ParseChannel(Value, Wanted) && Wanted == Chat.TypeChannel ? Value : FString::Printf(TEXT("number %d"), static_cast<int32>(Chat.TypeChannel));
	}
	else if (What == TEXT("line") || What == TEXT("noline"))
	{
		const FString Piece = Value.Replace(TEXT("_"), TEXT(" "));
		const bool bAll = What == TEXT("noline");
		const bool bHas = Chat.Lines.ContainsByPredicate([&Piece, bAll](const FBSUIChatLine& Line) { return (bAll || Line.bGroup) && (Line.Prefix + Line.Name + Line.Body).Contains(Piece); });
		Is = bHas == (What == TEXT("line")) ? Value : FString(bHas ? TEXT("there") : TEXT("not there"));
	}
	if (Is == Value)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIGroupExpect %s %s: yes"), *What, *Value);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIGroupExpect %s %s: NO, it is '%s'"), *What, *Value, *Is);
	}
}

namespace
{
	FString GroupCheatWord(const TArray<FString>& Words, int32 Index)
	{
		return Words.IsValidIndex(Index) ? Words[Index] : FString();
	}

	FAutoConsoleCommandWithWorldAndArgs GroupRightCommand(TEXT("BSUIGroupRight"), TEXT("Test: a right click on the hero of that name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World) { GroupRightNow(World, GroupCheatWord(Words, 0)); }));
	FAutoConsoleCommandWithWorldAndArgs GroupFrameCommand(TEXT("BSUIGroupFrame"), TEXT("Test: a right click on the group frame of that name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World) { GroupFrameNow(World, GroupCheatWord(Words, 0), GroupCheatWord(Words, 1) == TEXT("left")); }));
	FAutoConsoleCommandWithWorldAndArgs GroupPickCommand(TEXT("BSUIGroupPick"), TEXT("Test: a click on a row of the menu on a player."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World) { GroupPickNow(World, GroupCheatWord(Words, 0), GroupCheatWord(Words, 1) == TEXT("right"), GroupCheatWord(Words, 1) == TEXT("2"), GroupCheatWord(Words, 1) == TEXT("gone")); }));
	FAutoConsoleCommandWithWorldAndArgs GroupAnswerCommand(TEXT("BSUIGroupAnswer"), TEXT("Test: a click on Accept or Decline."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World) { GroupAnswerNow(World, GroupCheatWord(Words, 0), GroupCheatWord(Words, 1) == TEXT("2")); }));
	FAutoConsoleCommandWithWorldAndArgs GroupTabCommand(TEXT("BSUIGroupTab"), TEXT("Test: a click on the chat's Group tab."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { GroupTabNow(World); }));
	FAutoConsoleCommandWithWorldAndArgs GroupExpectCommand(TEXT("BSUIGroupExpect"), TEXT("Test: check one thing of the group's interface."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World) { GroupExpectNow(World, GroupCheatWord(Words, 0), GroupCheatWord(Words, 1)); }));
}

#endif
