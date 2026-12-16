// The emote wheel's layer (SBSEmoteWheel), and two questions the cursor asks of the HUD: is the pointer on a part where
// it is solid, and on anything of the HUD that takes the mouse (BSUIEmotes.cpp decides the cursor with them).

#include "SBSHudEmotes.h"
#include "SBSHud.h"
#include "BSUIEmotes.h"
#include "BSUIPaint.h"
#include "BSUISubsystem.h"
#include "BSText.h"

namespace
{
	/** A sector of the ring (Index of Count, 0 at 12 o'clock, clockwise) as convex pieces: each an arc of the outer rim
	 *  and the straight chord of the inner one, which the middle's disc, drawn after, covers. */
	void PaintSector(FBSUIPaint& Paint, const FVector2f& Centre, float Inner, float Outer, int32 Index, int32 Count, const FLinearColor& Color)
	{
		const float Width = 2.f * PI / static_cast<float>(FMath::Max(Count, 1));
		const float From = (static_cast<float>(Index) - 0.5f) * Width;
		const int32 Pieces = FMath::Max(1, FMath::CeilToInt(Width / (PI / 3.f)));   // no piece wider than 60 degrees
		const int32 Steps = 6;                                                          // points along each piece's outer arc
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const float A = From + Width * static_cast<float>(Piece) / static_cast<float>(Pieces);
			const float B = From + Width * static_cast<float>(Piece + 1) / static_cast<float>(Pieces);
			TArray<FVector2f, TInlineAllocator<Steps + 3>> Points;
			Points.Add(Centre + FBSEmoteWheel::SectorDirection(A) * Inner);
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const float Angle = FMath::Lerp(A, B, static_cast<float>(Step) / static_cast<float>(Steps));
				Points.Add(Centre + FBSEmoteWheel::SectorDirection(Angle) * Outer);
			}
			Points.Add(Centre + FBSEmoteWheel::SectorDirection(B) * Inner);
			Paint.Polygon(Points, Color);
		}
	}
}

int32 SBSEmoteWheel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !Subsystem->IsEmoteWheelOpen() || !Subsystem->GetStyle().IsLoaded())
	{
		return LayerId;
	}
	const TArray<FBSEmoteWheelEntry>& Entries = Subsystem->GetEmoteWheelEntries();
	const int32 Count = Entries.Num();
	if (Count == 0)
	{
		return LayerId;
	}
	FBSUIStyle& Style = Subsystem->GetStyle();
	const FBSUIModel& Model = Subsystem->GetModel();
	FBSUIPaint Paint(Style, AllottedGeometry, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A);
	// It comes up in a tenth of a second (the windows' own opening is about as quick).
	Paint.Alpha *= FMath::Clamp(static_cast<float>(Model.Now - Subsystem->GetEmoteWheel().OpenedAt) / 0.1f, 0.f, 1.f);

	// In design pixels: the layer fills the picture, its middle is the wheel's.
	const FVector2f Centre = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;
	float Inner = 0.f;
	float Outer = 0.f;
	Subsystem->GetEmoteWheelRadii(Inner, Outer);
	const int32 Hover = Subsystem->GetEmoteWheelHover();
	const float Width = 2.f * PI / static_cast<float>(Count);
	const float PlateAlpha = Style.Opacity(TEXT("plate.window"), 0.84f);

	// A soft shadow round it, the deep-blue plate, and a shade that darkens towards the rim as a window's panel does.
	Paint.Glow(Centre, FVector2f(Outer + 48.f), Style.Color(TEXT("cloak.950"), 0.6f), Style.Color(TEXT("cloak.950"), 0.f));
	Paint.Round(Centre, Outer, Style.Color(TEXT("cloak.900"), PlateAlpha));
	Paint.Ring(Centre, Inner, Outer, Style.Color(TEXT("cloak.700"), 0.18f), Style.Color(TEXT("cloak.950"), 0.4f));

	// The sector under the pointer: a warm light from the rim inwards.
	if (Hover != INDEX_NONE)
	{
		PaintSector(Paint, Centre, Inner, Outer - 4.f, Hover, Count, Style.Color(TEXT("thread.500"), 0.28f));
		PaintSector(Paint, Centre, Outer - 22.f, Outer - 4.f, Hover, Count, Style.Color(TEXT("rune.amber"), 0.22f));
	}

	// Thin gold lines between the sectors.
	const float Hair = Paint.Hairline(1.f);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector2f Way = FBSEmoteWheel::SectorDirection((static_cast<float>(Index) + 0.5f) * Width);
		Paint.Line(Centre + Way * (Inner + 6.f), Centre + Way * (Outer - 9.f), Hair, Style.Color(TEXT("thread.600"), 0.55f));
	}

	// The rim: a dark edge, the thread-gold band and a faint inner line; small gold diamonds where the sectors meet it.
	Paint.Ring(Centre, Outer, Outer + 2.f, Style.Color(TEXT("cloak.950"), 0.9f), Style.Color(TEXT("cloak.950"), 0.f));
	Paint.Ring(Centre, Outer - 3.f, Outer, Style.Color(TEXT("thread.400")), Style.Color(TEXT("thread.300")));
	Paint.Ring(Centre, Outer - 8.f, Outer - 7.f, Style.Color(TEXT("thread.600"), 0.6f), Style.Color(TEXT("thread.600"), 0.6f));
	TArray<FVector2f, TInlineAllocator<16>> Studs;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Studs.Add(Centre + FBSEmoteWheel::SectorDirection((static_cast<float>(Index) + 0.5f) * Width) * (Outer - 1.5f));
	}
	Paint.Diamonds(Studs, FVector2f(4.f, 4.f), Style.Color(TEXT("thread.300")));

	// The middle: a darker disc with its own gold rim, where nothing is chosen.
	Paint.Round(Centre, Inner, Style.Color(TEXT("cloak.950"), 0.94f));
	Paint.Ring(Centre, Inner - 2.5f, Inner, Style.Color(TEXT("thread.400")), Style.Color(TEXT("thread.300")));

	// Each sector's name on the ring's middle line; the lit one brighter.
	const FBSUITypeStyle& Label = Style.Type(TEXT("small.bold"));
	const float Middle = (Inner + Outer) * 0.5f;
	const float Room = FMath::Max(2.f * Middle * FMath::Sin(Width * 0.5f) - 8.f, 56.f);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector2f At = Centre + FBSEmoteWheel::SectorDirection(static_cast<float>(Index) * Width) * Middle;
		const FBox2f Rect(At - FVector2f(Room * 0.5f, 14.f), At + FVector2f(Room * 0.5f, 14.f));
		Paint.Text(Entries[Index].Name, Label, Rect, Index == Hover ? Style.Color(TEXT("thread.200")) : Style.Color(TEXT("ivory")), EBSUIAlign::Centre);
	}

	// In the middle: the emote under the pointer, else what the wheel is.
	const FBox2f MiddleRect(Centre - FVector2f(Inner - 8.f, 18.f), Centre + FVector2f(Inner - 8.f, 18.f));
	if (Hover != INDEX_NONE)
	{
		Paint.Text(Entries[Hover].Name, Style.Type(TEXT("heading")), MiddleRect, Style.Color(TEXT("thread.200")), EBSUIAlign::Centre);
	}
	else
	{
		Paint.Text(BSLOC("Emotes"), Style.Type(TEXT("label")), MiddleRect, Style.Color(TEXT("ivory.dim")), EBSUIAlign::Centre);
	}
	return Paint.GetLayer();
}

FReply SBSEmoteWheel::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !Subsystem->IsEmoteWheelOpen())
	{
		return FReply::Unhandled();
	}
	Pressed.Add(MouseEvent.GetEffectingButton(), Subsystem->GetEmoteWheelOpenedAt());
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		float Inner = 0.f;
		float Outer = 0.f;
		Subsystem->GetEmoteWheelRadii(Inner, Outer);
		const FVector2f Local(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
		const FVector2f FromCentre = Local - FVector2f(MyGeometry.GetLocalSize()) * 0.5f;
		const int32 Index = FBSEmoteWheel::SectorAt(FromCentre, Inner, Outer, Subsystem->GetEmoteWheelEntries().Num());
		if (Index != INDEX_NONE)
		{
			// The wheel shuts: its release goes to the game, which takes a lone release as nothing.
			Pressed.Remove(EKeys::LeftMouseButton);
			Subsystem->ChooseEmoteWheelSector(Index, TEXT("click"));
		}
	}
	// No click reaches the world or the camera while the wheel is open.
	return FReply::Handled();
}

FReply SBSEmoteWheel::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const double* PressedIn = Pressed.Find(MouseEvent.GetEffectingButton());
	const bool bOurs = PressedIn && Subsystem && Subsystem->IsEmoteWheelOpen() && *PressedIn == Subsystem->GetEmoteWheelOpenedAt();
	Pressed.Remove(MouseEvent.GetEffectingButton());
	return bOurs ? FReply::Handled() : FReply::Unhandled();
}

// ---------------------------------------------------------------------------------------------- the HUD under the pointer

bool SBSHudPart::IsSolidUnder(const FVector2f& Absolute) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !WantsPaint(Subsystem->GetModel()))
	{
		return false;
	}
	const FVector2f Local(GetTickSpaceGeometry().AbsoluteToLocal(Absolute));
	return IsSolidAt(Subsystem->GetStyle().Group(GroupName), Local);
}

bool SBSHudRoot::IsPointerOverHud(const FVector2f& Absolute, FName& OutPart) const
{
	static const FName World(TEXT("world"));
	for (const TTuple<FName, FName, TSharedPtr<SWidget>>& Entry : Parts)
	{
		const FName Part = Entry.Get<0>();
		const TSharedPtr<SWidget>& Widget = Entry.Get<2>();
		// Hidden, or never taking the mouse (the banner, the tooltips); the world's layer is the plates', over the world.
		if (!Widget.IsValid() || Part == World || Widget->GetVisibility() != EVisibility::Visible)
		{
			continue;
		}
		if (const SBSHudPart* const* Painter = HudParts.Find(Part))
		{
			if (*Painter && (*Painter)->IsSolidUnder(Absolute))
			{
				OutPart = Part;
				return true;
			}
			continue;
		}
		// The chat, and a layer that fills the picture while it shows.
		if (Widget->GetTickSpaceGeometry().IsUnderLocation(Absolute))
		{
			OutPart = Part;
			return true;
		}
	}
	OutPart = NAME_None;
	return false;
}
