// Shared route strokes for the two maps. All coordinates are local design pixels.
#include "BSUIQuestGuide.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"
#include "BSUITypes.h"
#include "BSText.h"

namespace
{
	const FLinearColor RouteInk(0.018f, 0.026f, 0.045f, 0.94f);

	// The quest's colour with more light in it, for the points along the way and a ring's upper edge.
	FLinearColor RouteLightOf(const FLinearColor& Colour)
	{
		return FLinearColor(FMath::Lerp(Colour.R, 1.f, 0.6f), FMath::Lerp(Colour.G, 1.f, 0.6f), FMath::Lerp(Colour.B, 1.f, 0.6f));
	}

	// A square scissor cannot keep line ends inside the round minimap.
	bool KeepInDisc(FVector2f& A, FVector2f& B, const FVector2f& Centre, float Reach)
	{
		const FVector2f D = B - A;
		const FVector2f F = A - Centre;
		const float A2 = D.SizeSquared();
		if (A2 < 0.01f) return false;
		const float T = -FVector2f::DotProduct(F, D) / A2;
		const float H2 = Reach * Reach - (F + D * T).SizeSquared();
		if (H2 <= 0.f) return false;
		const float Half = FMath::Sqrt(H2 / A2);
		const float Low = FMath::Max(0.f, T - Half);
		const float High = FMath::Min(1.f, T + Half);
		if (Low >= High) return false;
		B = A + D * High;
		A += D * Low;
		return true;
	}
}

void BSUIDrawRoute(FBSUIPaint& Paint, const FBSUIQuestGuide& Guide, const FVector2f& Hero,
	TFunctionRef<FVector2f(const FVector2f&)> Place, float Reach)
{
	if (Guide.Path.Num() < 2) return;
	const FLinearColor RouteGold = Guide.Colour;
	const FLinearColor RouteLight = RouteLightOf(Guide.Colour);
	const bool bSmall = Reach > 0.f;
	const FVector2f Centre = Place(Hero);
	struct FStroke
	{
		FVector2f From;
		FVector2f To;
	};
	TArray<FStroke, TInlineAllocator<64>> Strokes;
	FVector2f At = Centre;
	for (int32 I = 0; I < Guide.Path.Num(); ++I)
	{
		FVector2f A = At;
		At = Place(I == 0 ? Guide.Join : Guide.Path[I]);
		FVector2f B = At;
		if (bSmall && !KeepInDisc(A, B, Centre, Reach - 3.f)) continue;
		if (FVector2f::DistSquared(A, B) > 0.01f)
		{
			Paint.Line(A, B, bSmall ? 5.5f : 6.f, RouteInk);
			Strokes.Add(FStroke{ A, B });
		}
	}
	float Next = 29.f;
	for (const FStroke& Stroke : Strokes)
	{
		const FVector2f D = Stroke.To - Stroke.From;
		const FVector2f Along = D.GetSafeNormal();
		const FVector2f Side(-Along.Y, Along.X);
		const float Length = D.Size();
		Paint.Line(Stroke.From, Stroke.To, bSmall ? 2.5f : 3.f, RouteGold);
		for (; Next < Length; Next += bSmall ? 34.f : 42.f)
		{
			const FVector2f Tip = Stroke.From + Along * Next;
			if (bSmall && FVector2f::Distance(Centre, Tip) > Reach - 10.f) continue;
			for (float Sign : { -1.f, 1.f })
			{
				const FVector2f Wing = Tip - 5.f * Along + 4.f * Sign * Side;
				Paint.Line(Tip, Wing, 4.f, RouteInk);
				Paint.Line(Tip, Wing, 2.f, RouteLight);
			}
		}
		Next -= Length;
	}
}

void BSUIDrawDestination(FBSUIPaint& Paint, const FVector2f& At, float Size, const FLinearColor& Colour)
{
	const FLinearColor RouteGold = Colour;
	const FLinearColor RouteLight = RouteLightOf(Colour);
	Paint.Glow(At, FVector2f(Size * 2.f, Size * 2.f), RouteGold.CopyWithNewOpacity(0.55f), RouteGold.CopyWithNewOpacity(0.f));
	Paint.Ring(At, Size - 3.f, Size + 1.f, RouteInk, RouteInk);
	Paint.Ring(At, Size - 2.f, Size, RouteLight, RouteGold);
	for (const FVector2f& Dir : { FVector2f(1.f, 0.f), FVector2f(-1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(0.f, -1.f) })
	{
		Paint.Line(At + Dir * (Size + 1.f), At + Dir * (Size + 4.f), 2.f, RouteLight);
	}
}

void BSUIDrawGoalArrow(FBSUIPaint& Paint, const FVector2f& Centre, float Reach, const FVector2f& ToGoal, TConstArrayView<FLinearColor> Colours, float WayCm)
{
	const FLinearColor RouteGold = Colours.IsEmpty() ? FLinearColor::White : Colours[0];
	const FLinearColor RouteLight = RouteLightOf(RouteGold);
	const FVector2f Along = ToGoal.GetSafeNormal();
	const FVector2f Side(-Along.Y, Along.X);
	const FVector2f At = Centre + Along * Reach;
	Paint.Round(At, Colours.Num() > 1 ? 16.f : 14.f, RouteInk);
	if (Colours.Num() > 1)
	{
		// Two quests and more at one place: their colours share the ring.
		constexpr int32 Steps = 10;
		const float Part = 2.f * UE_PI / static_cast<float>(Colours.Num());
		for (int32 Index = 0; Index < Colours.Num(); ++Index)
		{
			FVector2f Slice[Steps + 2];
			Slice[0] = At;
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const float Angle = Part * (static_cast<float>(Index) + static_cast<float>(Step) / static_cast<float>(Steps)) - 0.5f * UE_PI;
				Slice[Step + 1] = At + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * 15.f;
			}
			Paint.Polygon(MakeArrayView(Slice), Colours[Index]);
		}
	}
	else
	{
		Paint.Round(At, 13.f, RouteGold);
	}
	Paint.Round(At, 11.5f, RouteInk);
	const FVector2f Tip = At + Along * 10.f;
	const FVector2f Base = At - Along * 7.f;
	const FVector2f Notch = At - Along * 3.f;
	for (float Sign : { -1.f, 1.f })
	{
		const FVector2f Wing[] = { Tip, Base + Side * (Sign * 8.f), Notch };
		Paint.Polygon(MakeArrayView(Wing), Sign > 0.f ? RouteLight : RouteGold);
	}
	const FString Distance = BSFMT("{Metres} m", { TEXT("Metres"), FMath::Max(1, FMath::RoundToInt(WayCm / 100.f)) });
	const FBSUITypeStyle Label = Paint.Style.Outlined(Paint.Style.Type(TEXT("small.bold")));
	const FVector2f Half(Paint.Measure(Distance, Label.Font) * 0.5f + 4.f, Label.LinePx * 0.5f + 1.f);
	const float AlongHalf = FMath::Abs(Along.X) * Half.X + FMath::Abs(Along.Y) * Half.Y;
	const FVector2f Mid = At - Along * (15.f + AlongHalf);
	const FBox2f Tag(Mid - Half, Mid + Half);
	Paint.Fill(Tag, RouteInk);
	Paint.Text(Distance, Label, Tag, RouteLight, EBSUIAlign::Centre, false);
}
