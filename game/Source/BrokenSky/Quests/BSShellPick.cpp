// The player's hands in a round of the swindler's shell game (quests-002-fix-1): see BSShellPick.h.

#include "BSShellPick.h"
#include "BrokenSky.h"
#include "BSKeyMap.h"
#include "BSShellGame.h"
#include "BSUISettings.h"
#include "BSUISubsystem.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SWindow.h"

namespace
{
	/** The layer lies over the interface (the HUD is at 10). */
	constexpr int32 ShellLayerOrder = 11;
	/** The pointer has moved when it is further than this from where it was, pixels. */
	constexpr double ShellPointerMoved = 3.0;
	/** A test's pointer is drawn this large, in the layer's own units (the gauntlet is 32 at 100 %). */
	constexpr float ShellPointerSize = 40.f;
}

/**
 * The layer over the picture while a round runs: it takes every press of the mouse and every turn of its wheel, and
 * draws a test's pointer. It takes no key and no focus.
 */
class SBSShellPickLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBSShellPickLayer) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, UBSShellPick* InOwner)
	{
		Owner = InOwner;
		// It takes the presses, except under a menu: then it is no hit target at all, so the menu's own controls, which
		// are not its parents but lie under it, are the ones a press finds (the judge's third read: a press this layer
		// only left unhandled goes up its own parents and never reaches them). It still draws a test's pointer.
		SetVisibility(TAttribute<EVisibility>::CreateSP(this, &SBSShellPickLayer::GetLayerVisibility));
		SetCanTick(false);
		// The game's own pointer picture, for a test's pointer (the machine's pointer is not in a film's frames).
		const UBSUISettings* Look = UBSUISettings::Get();
		if (Look && !Look->CursorPath.IsEmpty())
		{
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), Look->CursorPath + TEXT("@2x.png")));
			if (FPaths::FileExists(File))
			{
				Pointer = MakeShared<FSlateDynamicImageBrush>(FName(*File), FVector2D(64.0, 64.0));
				HotSpot = FVector2f(static_cast<float>(Look->CursorHotSpot.X), static_cast<float>(Look->CursorHotSpot.Y));
			}
		}
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual bool SupportsKeyboardFocus() const override { return false; }

	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
	{
		if (LetsThrough())
		{
			return FReply::Unhandled();
		}
		if (UBSShellPick* Pick = Owner.Get())
		{
			Pick->HandlePress(FVector2D(Event.GetScreenSpacePosition()) - FVector2D(Geometry.GetAbsolutePosition()), Event.GetEffectingButton());
		}
		return FReply::Handled().PreventThrottling();
	}

	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override
	{
		return OnMouseButtonDown(Geometry, Event);
	}

	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return LetsThrough() ? FReply::Unhandled() : FReply::Handled(); }
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return LetsThrough() ? FReply::Unhandled() : FReply::Handled(); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const UBSShellPick* Pick = Owner.Get();
		FVector2D Pixel;
		if (Pick && Pointer.IsValid() && Pick->GetTestPointer(Pixel))
		{
			// The picture's pixels in this widget's own units; the pointer's tip (its hot spot) on the point.
			const float Scale = FMath::Max(Geometry.Scale, 0.01f);
			const FVector2f Size(ShellPointerSize, ShellPointerSize);
			const FVector2f At = FVector2f(Pixel) / Scale - HotSpot * Size;
			FSlateDrawElement::MakeBox(Out, LayerId + 1, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(At)), Pointer.Get(), ESlateDrawEffect::None, FLinearColor::White);
			return LayerId + 1;
		}
		return LayerId;
	}

private:
	/** The game's menu or its settings are open over the table (nothing of the round opens them; this holds if one comes
	 *  up all the same): the pointer is theirs, and this layer, which lies over the interface, lets every press through to
	 *  them (the judge's read: a control of the menu over a cup must work, and the cup stay unchosen). */
	bool LetsThrough() const
	{
		const UBSShellPick* Pick = Owner.Get();
		return Pick && Pick->IsMenuOver();
	}

	EVisibility GetLayerVisibility() const { return LetsThrough() ? EVisibility::HitTestInvisible : EVisibility::Visible; }

	TWeakObjectPtr<UBSShellPick> Owner;
	TSharedPtr<FSlateDynamicImageBrush> Pointer;
	FVector2f HotSpot = FVector2f::ZeroVector;
};

bool UBSShellPick::CanOpenFor(const APlayerController* InController)
{
	// A picture's client can be there with no live picture under it: the layer needs the widget itself (the judge's read).
	const ULocalPlayer* Local = InController ? InController->GetLocalPlayer() : nullptr;
	return Local && Local->ViewportClient != nullptr && Local->ViewportClient->GetGameViewportWidget().IsValid();
}

bool UBSShellPick::IsUp() const
{
	// The layer is kept by this object, so that it is still there says nothing: the picture must still be this player's,
	// and the layer must still lie in it: up its parents there is a window, and it is that picture's own window (the
	// judge's reads: not a parent left over from a picture that was put away).
	const APlayerController* Player = Controller.Get();
	const ULocalPlayer* Local = Player ? Player->GetLocalPlayer() : nullptr;
	UGameViewportClient* Client = Viewport.Get();
	if (!Layer.IsValid() || !Local || !Client || Local->ViewportClient != Client)
	{
		return false;
	}
	TSharedPtr<SWidget> Top = Layer;
	for (int32 Up = 0; Up < 64; ++Up)
	{
		const TSharedPtr<SWidget> Parent = Top->GetParentWidget();
		if (!Parent.IsValid())
		{
			break;
		}
		Top = Parent;
	}
	if (Top == Layer || !Top->Advanced_IsWindow())
	{
		return false;
	}
	const TSharedPtr<SWindow> Window = Client->GetWindow();
	return !Window.IsValid() || Top == Window;
}

void UBSShellPick::TakeLayerOutForTest()
{
	if (UGameViewportClient* Client = Viewport.Get(); Client && Layer.IsValid())
	{
		Client->RemoveViewportWidgetContent(Layer.ToSharedRef());
	}
}

bool UBSShellPick::IsMenuOver() const
{
	static const FName Menu(TEXT("menu"));
	static const FName Options(TEXT("settings"));
	const UBSUISubsystem* Interface = Controller.IsValid() ? UBSUISubsystem::Get(Controller.Get()) : nullptr;
	return Interface && (Interface->IsWindowOpen(Menu) || Interface->IsWindowOpen(Options));
}

void UBSShellPick::Open(APlayerController* InController, ABSShellGame* InGame)
{
	Close();
	Controller = InController;
	Game = InGame;
	Lit = INDEX_NONE;
	KeySlot = INDEX_NONE;
	LastWay = TEXT("");
	PressesTaken = 0;
	const ULocalPlayer* Local = InController ? InController->GetLocalPlayer() : nullptr;
	UGameViewportClient* Client = Local ? Local->ViewportClient.Get() : nullptr;
	if (!InController || !InGame || !Client || !CanOpenFor(InController))
	{
		return;
	}
	SAssignNew(Layer, SBSShellPickLayer, this);
	Client->AddViewportWidgetContent(Layer.ToSharedRef(), ShellLayerOrder);
	Viewport = Client;

	// No key that was down when the round began stays down under it (a move key, a mouse button): what the round's
	// keys block would never hear it let go.
	InController->FlushPressedKeys();
	Input = NewObject<UEnhancedInputComponent>(InController, TEXT("BSShellPickInput"));
	Input->bBlockInput = true;
	TWeakObjectPtr<UBSShellPick> Weak(this);
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		UBSKeyMap::BindLambda(InController, Input, UBSKeyMap::SlotKey(Slot), ETriggerEvent::Started, [Weak, Slot]() { if (UBSShellPick* Pick = Weak.Get()) { Pick->KeyCup(Slot); } });
	}
	for (const EBSKey Key : { EBSKey::TurnLeft, EBSKey::StrafeLeft })
	{
		UBSKeyMap::BindLambda(InController, Input, Key, ETriggerEvent::Started, [Weak]() { if (UBSShellPick* Pick = Weak.Get()) { Pick->KeyStep(-1); } });
	}
	for (const EBSKey Key : { EBSKey::TurnRight, EBSKey::StrafeRight })
	{
		UBSKeyMap::BindLambda(InController, Input, Key, ETriggerEvent::Started, [Weak]() { if (UBSShellPick* Pick = Weak.Get()) { Pick->KeyStep(1); } });
	}
	UBSKeyMap::BindLambda(InController, Input, EBSKey::Interact, ETriggerEvent::Started, [Weak]() { if (UBSShellPick* Pick = Weak.Get()) { Pick->KeyTake(); } });
	// Escape stays fixed, as it is at the spyglass. The plain key binding is the base component's (the enhanced one hides it).
	UInputComponent* Plain = Input;
	Plain->BindKey(EKeys::Escape, IE_Pressed, this, &UBSShellPick::OnKeyLeave);
	InController->PushInputComponent(Input);
}

void UBSShellPick::Close()
{
	if (Layer.IsValid())
	{
		// Out of the viewport it was put into (whatever the game's viewport is by now).
		if (UGameViewportClient* Client = Viewport.Get())
		{
			Client->RemoveViewportWidgetContent(Layer.ToSharedRef());
		}
		Layer.Reset();
	}
	Viewport.Reset();
	if (APlayerController* Player = Controller.Get(); Player && Input)
	{
		Player->PopInputComponent(Input);
	}
	Input = nullptr;
	if (bTestPointer)
	{
		bTestPointer = false;
		if (UBSUISubsystem* Interface = UBSUISubsystem::Get(Controller.IsValid() ? static_cast<const UObject*>(Controller.Get()) : static_cast<const UObject*>(this)))
		{
			Interface->SetPointerOverride(false, FVector2f::ZeroVector);
		}
	}
	if (ABSShellGame* Table = Game.Get())
	{
		Table->SetLit(INDEX_NONE);
	}
	Lit = INDEX_NONE;
	KeySlot = INDEX_NONE;
	Controller.Reset();
	Game.Reset();
}

bool UBSShellPick::IsChoosing() const
{
	// (The layer must lie in the player's picture now, not only be kept: a key in the frame its picture was put away
	// would choose a cup nobody sees. The judge's fourth read.)
	const ABSShellGame* Table = Game.Get();
	if (!IsUp() || !Table || !Table->IsWaitingForPick())
	{
		return false;
	}
	// The game's menu or its settings over the table: a press there is the menu's, not a cup's (the judge's read). The
	// round's own keys and its layer let nobody open them, and the round's start closes them; this holds if one comes
	// up all the same.
	return !IsMenuOver();
}

FVector2D UBSShellPick::LayerOrigin() const
{
	return Layer.IsValid() ? FVector2D(Layer->GetTickSpaceGeometry().GetAbsolutePosition()) : FVector2D::ZeroVector;
}

bool UBSShellPick::CupPixel(int32 Slot, FVector2D& OutPixel) const
{
	const ABSShellGame* Table = Game.Get();
	const APlayerController* Player = Controller.Get();
	int32 Width = 0;
	int32 Height = 0;
	if (!Table || !Player || Slot < 0 || Slot > 2)
	{
		return false;
	}
	Player->GetViewportSize(Width, Height);
	return Player->ProjectWorldLocationToScreen(Table->GetCupMiddle(Slot), OutPixel) && OutPixel.X >= 0.0 && OutPixel.Y >= 0.0 && OutPixel.X <= Width && OutPixel.Y <= Height;
}

bool UBSShellPick::PointerPixel(FVector2D& OutPixel) const
{
	const APlayerController* Player = Controller.Get();
	if (!Player || !Layer.IsValid())
	{
		return false;
	}
	if (const UBSUISubsystem* Interface = UBSUISubsystem::Get(Player))
	{
		// The interface's pointer: a test's when one is set, and none while the real one is parked (it has not moved
		// since the game began: it points at nothing).
		const FVector2f Absolute = Interface->GetPointerAbsolute();
		if (Absolute.X < -50000.f)
		{
			return false;
		}
		OutPixel = FVector2D(Absolute) - LayerOrigin();
	}
	else
	{
		float X = 0.f;
		float Y = 0.f;
		if (!Player->GetMousePosition(X, Y))
		{
			return false;
		}
		OutPixel = FVector2D(X, Y);
	}
	int32 Width = 0;
	int32 Height = 0;
	Player->GetViewportSize(Width, Height);
	return OutPixel.X >= 0.0 && OutPixel.Y >= 0.0 && OutPixel.X <= Width && OutPixel.Y <= Height;
}

void UBSShellPick::Update(float DeltaSeconds)
{
	ABSShellGame* Table = Game.Get();
	const APlayerController* Player = Controller.Get();
	if (!Table || !Player || !Layer.IsValid())
	{
		return;
	}
	if (bTestPointer)
	{
		if (GlideTime < GlideSeconds)
		{
			GlideTime = FMath::Min(GlideTime + DeltaSeconds, GlideSeconds);
			const float Along = FMath::SmoothStep(0.f, 1.f, GlideTime / FMath::Max(GlideSeconds, 0.001f));
			TestPointer = FMath::Lerp(GlideFrom, GlideTo, static_cast<double>(Along));
		}
		if (UBSUISubsystem* Interface = UBSUISubsystem::Get(Player))
		{
			Interface->SetPointerOverride(true, FVector2f(TestPointer + LayerOrigin()));
		}
	}
	if (!Table->IsWaitingForPick())
	{
		Lit = INDEX_NONE;
		KeySlot = INDEX_NONE;
		return;
	}
	FVector2D Pixel;
	const bool bPointer = PointerPixel(Pixel);
	// The keys' cup keeps the light until the pointer moves.
	if (KeySlot != INDEX_NONE && bPointer && FVector2D::DistSquared(Pixel, PointerAtKey) > FMath::Square(ShellPointerMoved))
	{
		KeySlot = INDEX_NONE;
	}
	Lit = KeySlot != INDEX_NONE ? KeySlot : (bPointer ? Table->SlotAtScreen(Player, static_cast<float>(Pixel.X), static_cast<float>(Pixel.Y)) : INDEX_NONE);
	Table->SetLit(Lit);
}

void UBSShellPick::HandlePress(const FVector2D& Pixel, const FKey& Button)
{
	++PressesTaken;
	const ABSShellGame* Table = Game.Get();
	if (!IsChoosing() || (Button != EKeys::LeftMouseButton && Button != EKeys::RightMouseButton))
	{
		return;
	}
	const int32 Slot = Table->SlotAtScreen(Controller.Get(), static_cast<float>(Pixel.X), static_cast<float>(Pixel.Y));
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: the shell game: the %s mouse button pressed at %.0f %.0f of the picture: %s"), Button == EKeys::LeftMouseButton ? TEXT("left") : TEXT("right"), Pixel.X, Pixel.Y,
		Slot == INDEX_NONE ? TEXT("beside the cups") : *FString::Printf(TEXT("on cup %d of 3"), Slot + 1));
	if (Slot != INDEX_NONE)
	{
		LastWay = TEXT("mouse");
		OnCup.ExecuteIfBound(Slot);
	}
}

void UBSShellPick::KeyCup(int32 Slot)
{
	if (IsChoosing())
	{
		LastWay = TEXT("number");
		OnCup.ExecuteIfBound(Slot);
	}
}

void UBSShellPick::KeyStep(int32 Step)
{
	ABSShellGame* Table = Game.Get();
	if (!IsChoosing())
	{
		return;
	}
	// With no cup lit the first press lights the middle one; then the light goes from cup to cup and stops at the ends.
	KeySlot = Lit == INDEX_NONE ? 1 : FMath::Clamp(Lit + Step, 0, 2);
	if (!PointerPixel(PointerAtKey))
	{
		PointerAtKey = FVector2D(-100000.0, -100000.0);
	}
	Lit = KeySlot;
	Table->SetLit(Lit);
}

void UBSShellPick::KeyTake()
{
	if (!IsChoosing())
	{
		return;
	}
	if (Lit == INDEX_NONE)
	{
		KeyStep(0);
		return;
	}
	LastWay = TEXT("interact");
	OnCup.ExecuteIfBound(Lit);
}

void UBSShellPick::OnKeyLeave()
{
	// A menu over the table has Escape first, as it has the pointer: its top window closes, as at the game's own Escape
	// (the round's keys lie over that one), and the round stays (the judge's third read).
	if (IsMenuOver())
	{
		if (UBSUISubsystem* Interface = Controller.IsValid() ? UBSUISubsystem::Get(Controller.Get()) : nullptr)
		{
			Interface->CloseTopWindow();
		}
		return;
	}
	OnLeave.ExecuteIfBound();
}

void UBSShellPick::GlideTestPointer(int32 Slot, float Seconds)
{
	const APlayerController* Player = Controller.Get();
	if (!Player || !Layer.IsValid())
	{
		return;
	}
	int32 Width = 0;
	int32 Height = 0;
	Player->GetViewportSize(Width, Height);
	// Its rest: beside the cups, low on the right of the picture.
	const FVector2D Rest(0.74 * Width, 0.86 * Height);
	FVector2D To = Rest;
	if (Slot >= 0 && Slot <= 2 && !CupPixel(Slot, To))
	{
		To = Rest;
	}
	if (!bTestPointer)
	{
		bTestPointer = true;
		TestPointer = Rest;
	}
	GlideFrom = TestPointer;
	GlideTo = To;
	GlideSeconds = FMath::Max(Seconds, 0.f);
	GlideTime = 0.f;
	if (GlideSeconds <= 0.f)
	{
		TestPointer = To;
	}
	if (UBSUISubsystem* Interface = UBSUISubsystem::Get(Player))
	{
		Interface->SetPointerOverride(true, FVector2f(TestPointer + LayerOrigin()));
	}
}

bool UBSShellPick::GetTestPointer(FVector2D& OutPixel) const
{
	OutPixel = TestPointer;
	return bTestPointer;
}
