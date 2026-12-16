// A spyglass's lens over the picture: UBSSpyglassSubsystem says what the glass shows, this paints it.

#include "SBSHud.h"
#include "BSSpyglass.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "BSText.h"
#include "BSKeyMap.h"

int32 SBSSpyglassLayer::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const UBSSpyglassSubsystem* Glass = Subsystem ? UBSSpyglassSubsystem::Get(Subsystem) : nullptr;
	if (!Subsystem || !Glass || !Glass->IsOpen() || !Subsystem->GetStyle().IsLoaded())
	{
		return LayerId;
	}
	FBSUIStyle& Style = Subsystem->GetStyle();
	const FBSUIModel& Model = Subsystem->GetModel();
	const FBSSpyglassView& View = Glass->GetView();
	const UBSSpyglassSettings* Settings = UBSSpyglassSettings::Get();
	FBSUIPaint Paint(Style, AllottedGeometry, OutDrawElements, LayerId + 1, InWidgetStyle.GetColorAndOpacityTint().A);
	const FVector2f Screen(AllottedGeometry.GetLocalSize());
	const FVector2f Centre = Screen * 0.5f;
	const float Radius = Settings->LensShare * FMath::Min(Screen.X, Screen.Y);
	const float Far = Screen.Size();   // beyond every corner

	// The glass closes in from the dark in a fifth of a second.
	const float Opening = FMath::Clamp(static_cast<float>(Model.Now - Model.SpyglassChanged) / 0.2f, 0.f, 1.f);
	const FLinearColor Black(0.004f, 0.004f, 0.006f, 1.f);
	const FLinearColor Clear(0.004f, 0.004f, 0.006f, 0.f);

	// Outside the lens: black. Its inner edge is soft, as the edge of a real glass is, and the picture darkens a
	// little towards it.
	Paint.Ring(Centre, Radius * 0.62f, Radius - 14.f, Clear, FLinearColor(Black.R, Black.G, Black.B, 0.22f));
	Paint.Ring(Centre, Radius - 14.f, Radius, FLinearColor(Black.R, Black.G, Black.B, 0.22f), Black);
	Paint.Ring(Centre, Radius, Far, Black, Black);
	if (Opening < 1.f)
	{
		Paint.Ring(Centre, 0.f, Radius, FLinearColor(Black.R, Black.G, Black.B, 1.f - Opening), FLinearColor(Black.R, Black.G, Black.B, 1.f - Opening));
	}

	// The brass rim: a dark line, the brass, a bright line on its inner lip.
	const FLinearColor Brass = Style.Color(TEXT("thread.400"));
	const FLinearColor BrassBright = Style.Color(TEXT("thread.300"));
	const FLinearColor BrassDark(Brass.R * 0.35f, Brass.G * 0.3f, Brass.B * 0.25f, 1.f);
	Paint.Ring(Centre, Radius - 1.5f, Radius + 1.f, BrassBright, Brass);
	Paint.Ring(Centre, Radius + 1.f, Radius + 7.f, Brass, BrassDark);
	Paint.Ring(Centre, Radius + 7.f, Radius + 9.f, BrassDark, Black);

	// The middle of the glass: a small ring a sight is held in, and a clock that fills while one is held there.
	const FLinearColor Ivory = Style.Color(TEXT("ivory"));
	// (The same share of the lens as the hold's own reach: what is inside the ring counts.)
	const float Mark = FMath::Max(Radius * Settings->AimShare, 12.f);
	// (A dark line under the pale one: on sunlit grass the pale ring alone was hardly seen.)
	const FLinearColor Shade(0.f, 0.f, 0.f, 0.45f);
	Paint.Ring(Centre, Mark - 3.f, Mark + 3.f, Shade, Shade);
	Paint.Ring(Centre, Mark - 1.5f, Mark, FLinearColor(Ivory.R, Ivory.G, Ivory.B, 0.2f), FLinearColor(Ivory.R, Ivory.G, Ivory.B, 0.9f));
	Paint.Ring(Centre, Mark, Mark + 1.5f, FLinearColor(Ivory.R, Ivory.G, Ivory.B, 0.9f), FLinearColor(Ivory.R, Ivory.G, Ivory.B, 0.2f));
	if (View.Held != INDEX_NONE && View.HeldShare > 0.f)
	{
		Paint.Ring(Centre, Mark + 4.f, Mark + 13.f, Shade, Shade);
		Paint.Ring(Centre, Mark + 5.f, Mark + 12.f, BrassBright, BrassBright, View.HeldShare);
		const FBSUITypeStyle Steady = Style.Outlined(Style.Type(TEXT("small.bold")));
		Paint.Text(BSLOC("Hold steady"), Steady, FBox2f(FVector2f(Centre.X - 120.f, Centre.Y + Mark + 18.f), FVector2f(Centre.X + 120.f, Centre.Y + Mark + 40.f)), BrassBright, EBSUIAlign::Centre, false);
	}

	// Which way the others lie: after a while with nothing found, a small brass mark on the rim towards each sight that
	// is not found and not in the lens. It says where to turn, not what is there.
	const double Since = Model.Now - FMath::Max(View.LineAt, View.OpenedAt);
	if (Settings->HintSeconds > 0.f && Since >= Settings->HintSeconds)
	{
		const float HintAlpha = FMath::Clamp(static_cast<float>(Since - Settings->HintSeconds) / 0.6f, 0.f, 1.f);
		for (const FBSSpyglassSight& Sight : View.Sights)
		{
			if (Sight.bFound || Sight.OffDegrees <= View.LensHalfAngle * 0.9f)
			{
				continue;
			}
			// Right is right and up is up on the picture (its y runs down).
			FVector2f Way(Sight.OffYaw, -Sight.OffPitch);
			if (!Way.Normalize())
			{
				continue;
			}
			const FVector2f Side(-Way.Y, Way.X);
			const FVector2f Tip = Centre + Way * (Radius - 10.f);
			const FVector2f Base = Centre + Way * (Radius - 34.f);
			const FVector2f Points[3] = { Tip, Base + Side * 11.f, Base - Side * 11.f };
			const FVector2f Under[3] = { Centre + Way * (Radius - 6.f), Base - Way * 3.f + Side * 15.f, Base - Way * 3.f - Side * 15.f };
			Paint.Polygon(Under, FLinearColor(0.f, 0.f, 0.f, 0.5f * HintAlpha));
			Paint.Polygon(Points, FLinearColor(BrassBright.R, BrassBright.G, BrassBright.B, 0.9f * HintAlpha));
		}
	}

	// The sight's line, low in the glass, for a few seconds after it is found.
	const float LineAge = static_cast<float>(Model.Now - View.LineAt);
	if (!View.Line.IsEmpty() && LineAge >= 0.f && LineAge < Settings->LineSeconds)
	{
		const float Fade = FMath::Clamp(LineAge / 0.25f, 0.f, 1.f) * FMath::Clamp((Settings->LineSeconds - LineAge) / 0.6f, 0.f, 1.f);
		// In the black to the right of the lens where the picture is wide enough for it (it then covers nothing of
		// what he looks at); on a narrow picture low in the lens, on a soft dark plate.
		const float Room = Screen.X - (Centre.X + Radius + 9.f) - 56.f;
		const bool bBeside = Room >= 300.f;
		const FBSUITypeStyle& Type = Style.Type(bBeside ? TEXT("heading") : TEXT("body.bold"));
		const float Width = bBeside ? FMath::Min(Room, 420.f) : Radius * 1.25f;
		TArray<FString> Rows;
		FBSUIPaint::WrapText(View.Line, Type.Font, Width, Paint.GetScale(), bBeside ? 6 : 3, Rows);
		const float RowHeight = bBeside ? 34.f : 26.f;
		const float Before = Paint.Alpha;
		Paint.Alpha *= Fade;
		if (bBeside)
		{
			const float BesideLeft = Centre.X + Radius + 9.f + 32.f;
			const float Top = Centre.Y - RowHeight * Rows.Num() * 0.5f;
			for (int32 Row = 0; Row < Rows.Num(); ++Row)
			{
				Paint.Text(Rows[Row], Type, FBox2f(FVector2f(BesideLeft, Top + RowHeight * Row), FVector2f(BesideLeft + Width, Top + RowHeight * (Row + 1))), Ivory, EBSUIAlign::Left, false);
			}
		}
		else
		{
			const float Top = Centre.Y + Radius * 0.42f;
			Paint.SoftPlate(FBox2f(FVector2f(Centre.X - Width * 0.5f - 12.f, Top - 6.f), FVector2f(Centre.X + Width * 0.5f + 12.f, Top + RowHeight * Rows.Num() + 6.f)), FVector2f(26.f, 18.f),
				FLinearColor(Black.R, Black.G, Black.B, 0.62f));
			for (int32 Row = 0; Row < Rows.Num(); ++Row)
			{
				Paint.Text(Rows[Row], Type, FBox2f(FVector2f(Centre.X - Width * 0.5f, Top + RowHeight * Row), FVector2f(Centre.X + Width * 0.5f, Top + RowHeight * (Row + 1))), Ivory, EBSUIAlign::Centre, false);
			}
		}
		Paint.Alpha = Before;
	}

	// Under the lens: how many sights are found, as marks and in words; the keys in the corner.
	int32 Found = 0;
	for (const FBSSpyglassSight& Sight : View.Sights)
	{
		Found += Sight.bFound ? 1 : 0;
	}
	const float Gap = 22.f;
	const float MarksY = FMath::Min(Centre.Y + Radius + 26.f, Screen.Y - 16.f);
	const float MarksLeft = Centre.X - Gap * (View.Sights.Num() - 1) * 0.5f;
	for (int32 Index = 0; Index < View.Sights.Num(); ++Index)
	{
		const FVector2f At(MarksLeft + Gap * Index, MarksY);
		Paint.Round(At, 8.f, Brass);
		Paint.Round(At, 6.f, View.Sights[Index].bFound ? BrassBright : FLinearColor(0.07f, 0.07f, 0.09f, 1.f));
	}
	// The keys: in the black to the left of the lens, at its middle's height and right-aligned to its rim, so the eye
	// has a short way to them; on a narrow picture in the lower left corner.
	const FBSUITypeStyle& Words = Style.Type(TEXT("body"));
	const FBSUITypeStyle& WordsBold = Style.Type(TEXT("body.bold"));
	const FLinearColor Dim = Style.Color(TEXT("ivory.dim"));
	const float RoomLeft = Centre.X - Radius - 9.f - 56.f;
	const bool bBesideLeft = RoomLeft >= 300.f;
	const float KeysWidth = bBesideLeft ? FMath::Min(RoomLeft, 400.f) : FMath::Max(Screen.X - 56.f, 220.f);
	const float KeysLeft = bBesideLeft ? Centre.X - Radius - 9.f - 32.f - KeysWidth : 28.f;
	const float KeysTop = bBesideLeft ? Centre.Y - 58.f : Screen.Y - 128.f;
	const EBSUIAlign KeysAlign = bBesideLeft ? EBSUIAlign::Right : EBSUIAlign::Left;
	const float Line = 28.f;
	Paint.Text(BSFMT("Sights found: {Found} of {Sights}", { TEXT("Found"), Found }, { TEXT("Sights"), View.Sights.Num() }), WordsBold, FBox2f(FVector2f(KeysLeft, KeysTop), FVector2f(KeysLeft + KeysWidth, KeysTop + Line)), Ivory, KeysAlign, false);
	Paint.Text(Found >= View.Sights.Num() ? BSLOC("You have seen them all.") : BSLOC("Hold a sight in the middle of the glass."), Words, FBox2f(FVector2f(KeysLeft, KeysTop + Line), FVector2f(KeysLeft + KeysWidth, KeysTop + Line * 2.f)), Dim, KeysAlign, false);
	Paint.Text(BSLOC("Hold a mouse button and move: look"), Words, FBox2f(FVector2f(KeysLeft, KeysTop + Line * 2.f), FVector2f(KeysLeft + KeysWidth, KeysTop + Line * 3.f)), Dim, KeysAlign, false);
	Paint.Text(BSFMT("Wheel: zoom.  {Key} or Esc: leave the glass", UBSKeyMap::Arg(Subsystem, TEXT("Key"), EBSKey::Interact)), Words, FBox2f(FVector2f(KeysLeft, KeysTop + Line * 3.f), FVector2f(KeysLeft + KeysWidth, KeysTop + Line * 4.f)), Dim, KeysAlign, false);
	return Paint.GetLayer();
}
