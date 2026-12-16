#include "SBSHud.h"
#include "BSUIIcons.h"
#include "BSUICost.h"
#include "BSUIProjector.h"
#include "BSUISettings.h"
#include "BSCameraSettings.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	float Clamp01(float Value)
	{
		return FMath::Clamp(Value, 0.f, 1.f);
	}

	float EaseOutCubic(float T)
	{
		const float Inverse = 1.f - Clamp01(T);
		return 1.f - Inverse * Inverse * Inverse;
	}

}

void SBSWorldLayer::Construct(const FArguments& InArgs, UBSUISubsystem* InOwner)
{
	Owner = InOwner;
	const int32 Count = FMath::Max(1, InOwner->GetSettings()->MaxNameplates);
	PlateItems.Reserve(Count);
	Slots.Reserve(Count);
	Hits.Reserve(Count);
	ShownBoxes.Reserve(Count);
}

int32 SBSWorldLayer::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !Subsystem->GetStyle().IsLoaded())
	{
		return LayerId;
	}
	APlayerController* Controller = Subsystem->GetPlayerController();
	if (!Controller)
	{
		return LayerId;
	}
	const FBSUIModel& Model = Subsystem->GetModel();
	FBSUIPaint Paint(Subsystem->GetStyle(), AllottedGeometry, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A);
	// The engine gives a point of the world in pixels of the game's picture; this widget draws in design pixels.
	const float PixelsToLocal = 1.f / FMath::Max(AllottedGeometry.Scale, 0.01f);

	// A bubble follows its speaker's plate to its final position in the crowd.
	const double Began = FPlatformTime::Seconds();
	const bool bPlates = Subsystem->IsPartVisible(TEXT("nameplates")) && Subsystem->GetSettings()->bShowNameplates;
	const bool bBubbles = Subsystem->IsPartVisible(TEXT("bubbles"));
	{
		BSUI_COST("plates: laying out");
		LayOut(Paint, Model, Controller, PixelsToLocal, bPlates, bBubbles);
	}
	if (bPlates)
	{
		BSUI_COST("plates: painting");
		PaintPlates(Paint, Model);
	}
	if (UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(Subsystem))
	{
		Icons->NoteFrame(Model, *Controller, PixelsToLocal);
	}
	if (bBubbles)
	{
		PaintBubbles(Paint, Model);
	}
	const double Took = FPlatformTime::Seconds() - Began;
	Check.PaintSeconds += Took;
	Check.PaintWorst = FMath::Max(Check.PaintWorst, Took);
	++Check.Paints;
	if (Subsystem->IsPartVisible(TEXT("floating")))
	{
		PaintFloating(Paint, Model, Controller, PixelsToLocal);
	}
	return Paint.GetLayer();
}

void SBSWorldLayer::PaintFloating(FBSUIPaint& Paint, const FBSUIModel& Model, APlayerController* Controller, float PixelsToLocal) const
{
	if (Model.Floating.IsEmpty())
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const FBSUIProjector Project(Controller);
	for (const FBSUIFloatingText& Float : Model.Floating)
	{
		const bool bCrit = Float.Kind == EBSFloatingText::Crit;
		const bool bWord = Float.Kind == EBSFloatingText::Miss;
		const float Life = bWord ? 0.7f : 0.9f;
		const float Age = static_cast<float>(Model.Now - Float.Start);
		if (Age < 0.f || Age >= Life)
		{
			continue;
		}
		FVector World = Float.WorldLocation;
		if (const AActor* Over = Float.Over.Get())
		{
			World = Over->GetActorLocation() + FVector(0.0, 0.0, 30.0);
		}
		FVector2D Pixel;
		if (!Project.ToScreen(World, Pixel))
		{
			continue;
		}
		const float Share = Age / Life;
		// Rises 64 pixels, drifts up to 24 to one side, holds, then fades over the last 0.4 s.
		FVector2f At(static_cast<float>(Pixel.X) * PixelsToLocal, static_cast<float>(Pixel.Y) * PixelsToLocal);
		At += Float.StartOffset;
		At.Y -= 64.f * EaseOutCubic(Share);
		At.X += 24.f * Float.Side * EaseOutCubic(Share);
		const float Alpha = 1.f - Clamp01((Age - (Life - 0.4f)) / 0.4f);

		// It pops: 1.35 times its size settling in 0.12 s; a critical hit 1.7 times, with a shake.
		float Pop = 1.f;
		if (!bWord)
		{
			Pop = FMath::Lerp(bCrit ? 1.7f : 1.35f, 1.f, EaseOutCubic(Age / 0.12f));
			if (bCrit && Age < 0.12f)
			{
				At.X += 3.f * FMath::Sin(Age * 150.f);
			}
		}

		FName Token = TEXT("hit.dealt");
		switch (Float.Kind)
		{
		case EBSFloatingText::Crit: Token = TEXT("hit.crit"); break;
		case EBSFloatingText::Taken: Token = TEXT("hit.taken"); break;
		case EBSFloatingText::Heal: Token = TEXT("hit.heal"); break;
		case EBSFloatingText::Miss: Token = TEXT("hit.miss"); break;
		case EBSFloatingText::Experience: Token = TEXT("hit.xp"); break;
		default: break;
		}
		const FBSUITypeStyle& Base = Style.Type(bCrit ? TEXT("combat.crit") : TEXT("combat"));
		// A miss is the combat face at 22 pixels.
		const FBSUITypeStyle Type = Style.Scaled(Base, bWord ? 22.f / FMath::Max(Base.SizePx, 1.f) : Pop);
		Paint.Text(Float.Text, Type, FBox2f(FVector2f(At.X - 200.f, At.Y - Type.LinePx * 0.5f), FVector2f(At.X + 200.f, At.Y + Type.LinePx * 0.5f)),
			Style.Color(Token, Alpha), EBSUIAlign::Centre, false);

		// The count behind "what he deals and what he takes never lie on each other": the box of each number drawn in
		// this frame (its letters, not its line), the hero's against everybody else's.
		FDrawnFloat Drawn;
		const FVector2f Half(Paint.Measure(Float.Text, Type.Font) * 0.5f, Type.SizePx * 0.36f);
		Drawn.Box = FBox2f(At - Half, At + Half);
		Drawn.bOverHero = Float.Over.IsValid() && Float.Over.Get() == Controller->GetPawn();
		for (const FDrawnFloat& Earlier : FloatsDrawn)
		{
			if (Earlier.bOverHero != Drawn.bOverHero && Earlier.Box.Min.X < Drawn.Box.Max.X && Drawn.Box.Min.X < Earlier.Box.Max.X
				&& Earlier.Box.Min.Y < Drawn.Box.Max.Y && Drawn.Box.Min.Y < Earlier.Box.Max.Y)
			{
				++FloatsOnEachOther;
			}
			bFloatsOfBothSeen = bFloatsOfBothSeen || Earlier.bOverHero != Drawn.bOverHero;
		}
		FloatsDrawn.Add(Drawn);
	}
	FloatsDrawn.Reset();
}

FReply SBSWorldLayer::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	// The nearest plate was drawn last: look from the end.
	for (int32 Index = Hits.Num() - 1; Index >= 0; --Index)
	{
		const FHit& Hit = Hits[Index];
		if (Local.X >= Hit.Rect.Min.X && Local.X < Hit.Rect.Max.X && Local.Y >= Hit.Rect.Min.Y && Local.Y < Hit.Rect.Max.Y)
		{
			if (AActor* Actor = Hit.Actor.Get())
			{
				// The press is the world's as well (D029): a drag from a plate turns the camera. The plate is kept, and
				// its unit becomes the target at the release if the press was a click (FBSPlayCamera::TickPlate).
				bPlatePressed = true;
				PressedPlate = Actor;
				PressedPlateSeconds = FPlatformTime::Seconds();
				return FReply::Unhandled();
			}
		}
	}
	// Anything else belongs to the world: the camera, a click on a unit.
	return FReply::Unhandled();
}

FReply SBSWorldLayer::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only a release that comes here: the game's picture had not taken the mouse for the press (a window that is not
	// the active one, a test's click through Slate), so nothing was dragged. The plate's unit is the target at once;
	// the play camera says it again after the game's own click handlers have had the release.
	UBSUISubsystem* Subsystem = Owner.Get();
	if (Subsystem && bPlatePressed && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		&& FPlatformTime::Seconds() - PressedPlateSeconds <= UBSCameraSettings::Get()->ClickSeconds)
	{
		if (AActor* Actor = PressedPlate.Get())
		{
			Subsystem->SetTarget(Actor);
		}
	}
	return FReply::Unhandled();
}

bool SBSWorldLayer::GetPlateCentre(const AActor* Unit, FVector2f& OutAbsolute) const
{
	for (const FHit& Hit : Hits)
	{
		if (Hit.Actor.Get() == Unit)
		{
			OutAbsolute = FVector2f(GetTickSpaceGeometry().LocalToAbsolute(Hit.Rect.GetCenter()));
			return true;
		}
	}
	return false;
}
