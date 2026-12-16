#include "BSUIMapSigns.h"
#include "BSUIIcons.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"

namespace
{
	const FLinearColor SignInk(0.004f, 0.008f, 0.02f);
	const FLinearColor SignWhite(0.92f, 0.94f, 1.f);
	const FLinearColor SignGold(1.f, 0.62f, 0.12f);
	const FLinearColor SignGoldLight(1.f, 0.83f, 0.42f);
	const FLinearColor SignNavy(0.012f, 0.05f, 0.16f);
	const FLinearColor SignGrey(0.30f, 0.34f, 0.42f);
	const FLinearColor SignGreyDark(0.035f, 0.045f, 0.065f);
	const FLinearColor SignGreyLight(0.62f, 0.66f, 0.74f);

	FLinearColor SignMix(const FLinearColor& A, const FLinearColor& B, float Share)
	{
		return FLinearColor(FMath::Lerp(A.R, B.R, Share), FMath::Lerp(A.G, B.G, Share), FMath::Lerp(A.B, B.B, Share), A.A);
	}

	/** The points of a circle of radius 1 in so many steps (up to 40), made once. */
	TConstArrayView<FVector2f> SignCircle(int32 Steps)
	{
		static TArray<FVector2f> Known[41];
		TArray<FVector2f>& Round = Known[FMath::Clamp(Steps, 3, 40)];
		if (Round.IsEmpty())
		{
			for (int32 Index = 0; Index < FMath::Clamp(Steps, 3, 40); ++Index)
			{
				const float Angle = 2.f * UE_PI * static_cast<float>(Index) / static_cast<float>(FMath::Clamp(Steps, 3, 40));
				Round.Add(FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
			}
		}
		return Round;
	}

	/** A sign being made: convex shapes one over another, in shares of its half height, drawn in one go. */
	struct FSignPen
	{
		FVector2f At;
		float Half;
		float Fade;
		TArray<FVector2f, TInlineAllocator<320>> Points;
		TArray<FBSUIPaint::FPart, TInlineAllocator<40>> Parts;

		FSignPen(const FVector2f& InAt, float InHalf, float InFade) : At(InAt), Half(InHalf), Fade(InFade) {}

		void Shape(TConstArrayView<FVector2f> Outline, const FLinearColor& Colour)
		{
			FBSUIPaint::FPart Part;
			Part.First = Points.Num();
			Part.Count = Outline.Num();
			Part.Color = Colour.CopyWithNewOpacity(Colour.A * Fade);
			for (const FVector2f& Point : Outline)
			{
				Points.Add(At + Point * Half);
			}
			Parts.Add(Part);
		}
		void Shape(std::initializer_list<FVector2f> Outline, const FLinearColor& Colour)
		{
			Shape(MakeArrayView(Outline.begin(), static_cast<int32>(Outline.size())), Colour);
		}
		void Disc(const FVector2f& Centre, float Radius, const FLinearColor& Colour)
		{
			TArray<FVector2f, TInlineAllocator<40>> Round;
			for (const FVector2f& Point : SignCircle(FMath::Clamp(FMath::RoundToInt32(Radius * Half * 2.f), 12, 40)))
			{
				Round.Add(Centre + Point * Radius);
			}
			Shape(MakeArrayView(Round), Colour);
		}
		void Stroke(const FVector2f& A, const FVector2f& B, float Width, const FLinearColor& Colour)
		{
			const FVector2f Along = (B - A).GetSafeNormal();
			const FVector2f Across = FVector2f(-Along.Y, Along.X) * (0.5f * Width);
			Shape({ A + Across, B + Across, B - Across, A - Across }, Colour);
		}
		/** A line through several points with round joints and ends. */
		void Bent(TConstArrayView<FVector2f> Path, float Width, const FLinearColor& Colour)
		{
			for (int32 Index = 0; Index < Path.Num(); ++Index)
			{
				Disc(Path[Index], Width * 0.5f, Colour);
				if (Index > 0)
				{
					Stroke(Path[Index - 1], Path[Index], Width, Colour);
				}
			}
		}
		void Diamond(float Across, float Down, const FLinearColor& Colour)
		{
			Shape({ FVector2f(0.f, -Down), FVector2f(Across, 0.f), FVector2f(0.f, Down), FVector2f(-Across, 0.f) }, Colour);
		}
		/** Share Index of Count of the diamond, cut by upright lines. */
		void DiamondShare(float Across, float Down, int32 Index, int32 Count, const FLinearColor& Colour)
		{
			const float From = -Across + 2.f * Across * static_cast<float>(Index) / static_cast<float>(Count);
			// (A little under the next one, so that no dark line shows between two colours.)
			const float To = FMath::Min(Across, -Across + 2.f * Across * static_cast<float>(Index + 1) / static_cast<float>(Count) + (Index + 1 < Count ? 0.06f : 0.f));
			auto High = [Across, Down](float X) { return Down * (1.f - FMath::Abs(X) / Across); };
			TArray<FVector2f, TInlineAllocator<6>> Outline;
			Outline.Add(FVector2f(From, -High(From)));
			if (From < 0.f && To > 0.f)
			{
				Outline.Add(FVector2f(0.f, -Down));
			}
			if (High(To) > 0.001f)
			{
				Outline.Add(FVector2f(To, -High(To)));
			}
			Outline.Add(FVector2f(To, High(To)));
			if (From < 0.f && To > 0.f)
			{
				Outline.Add(FVector2f(0.f, Down));
			}
			if (High(From) > 0.001f)
			{
				Outline.Add(FVector2f(From, High(From)));
			}
			Shape(MakeArrayView(Outline), Colour);
		}
		/** Share Index of Count of a disc, by angle from 12 o'clock. */
		void DiscShare(float Radius, int32 Index, int32 Count, const FLinearColor& Colour)
		{
			if (Count <= 1)
			{
				Disc(FVector2f::ZeroVector, Radius, Colour);
				return;
			}
			TArray<FVector2f, TInlineAllocator<24>> Outline;
			Outline.Add(FVector2f::ZeroVector);
			const float From = -0.5f * UE_PI + 2.f * UE_PI * static_cast<float>(Index) / static_cast<float>(Count);
			const float Span = 2.f * UE_PI / static_cast<float>(Count);
			const int32 Steps = FMath::Max(4, 20 / Count);
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const float Angle = From + Span * static_cast<float>(Step) / static_cast<float>(Steps);
				Outline.Add(FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
			Shape(MakeArrayView(Outline), Colour);
		}
		void Exclamation(const FLinearColor& Colour, float Scale = 1.f)
		{
			Shape({ FVector2f(-0.17f, -0.52f) * Scale, FVector2f(0.17f, -0.52f) * Scale, FVector2f(0.10f, 0.14f) * Scale, FVector2f(-0.10f, 0.14f) * Scale }, Colour);
			Disc(FVector2f(0.f, 0.37f) * Scale, 0.145f * Scale, Colour);
		}
		void Question(const FLinearColor& Colour)
		{
			TArray<FVector2f, TInlineAllocator<12>> Hook;
			for (int32 Step = 0; Step <= 7; ++Step)
			{
				const float Angle = FMath::DegreesToRadians(188.f + 220.f * static_cast<float>(Step) / 7.f);
				Hook.Add(FVector2f(0.f, -0.24f) + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * 0.29f);
			}
			Hook.Add(FVector2f(0.f, 0.14f));
			Bent(MakeArrayView(Hook), 0.22f, Colour);
			Disc(FVector2f(0.f, 0.50f), 0.145f, Colour);
		}
		void Draw(FBSUIPaint& Paint) { Paint.Polygons(MakeArrayView(Points), MakeArrayView(Parts)); }
	};

	/** What stands on a service's disc, by its kit piece (the same thing the sign over the head shows). */
	void SignGlyph(FSignPen& Pen, FName Piece, const FLinearColor& Light, const FLinearColor& Dark)
	{
		static const FName Trader(TEXT("marker_service_trader"));
		static const FName Trainer(TEXT("marker_service_trainer"));
		static const FName Guild(TEXT("marker_service_guild"));
		static const FName Travel(TEXT("marker_service_travel"));
		if (Piece == Trader)
		{
			// A purse: its mouth, its tie, its belly.
			Pen.Shape({ FVector2f(-0.30f, -0.52f), FVector2f(0.30f, -0.52f), FVector2f(0.14f, -0.22f), FVector2f(-0.14f, -0.22f) }, Light);
			Pen.Disc(FVector2f(0.f, 0.16f), 0.41f, Light);
			Pen.Stroke(FVector2f(-0.24f, -0.21f), FVector2f(0.24f, -0.21f), 0.11f, Dark);
		}
		else if (Piece == Trainer)
		{
			// An anvil, and the hammer over it.
			Pen.Shape({ FVector2f(-0.60f, -0.04f), FVector2f(0.46f, -0.04f), FVector2f(0.46f, 0.20f), FVector2f(-0.28f, 0.20f) }, Light);
			Pen.Shape({ FVector2f(-0.16f, 0.16f), FVector2f(0.26f, 0.16f), FVector2f(0.20f, 0.42f), FVector2f(-0.10f, 0.42f) }, Light);
			Pen.Shape({ FVector2f(-0.32f, 0.36f), FVector2f(0.42f, 0.36f), FVector2f(0.42f, 0.54f), FVector2f(-0.32f, 0.54f) }, Light);
			Pen.Stroke(FVector2f(0.02f, -0.30f), FVector2f(0.48f, -0.52f), 0.13f, Light);
			Pen.Stroke(FVector2f(-0.13f, -0.47f), FVector2f(0.06f, -0.13f), 0.26f, Light);
		}
		else if (Piece == Guild)
		{
			// A banner with two tails, and the star on it.
			Pen.Shape({ FVector2f(-0.38f, -0.48f), FVector2f(0.03f, -0.48f), FVector2f(0.03f, 0.24f), FVector2f(-0.38f, 0.54f) }, Light);
			Pen.Shape({ FVector2f(-0.03f, -0.48f), FVector2f(0.38f, -0.48f), FVector2f(0.38f, 0.54f), FVector2f(-0.03f, 0.24f) }, Light);
			Pen.Stroke(FVector2f(-0.50f, -0.48f), FVector2f(0.50f, -0.48f), 0.13f, Light);
			Pen.Shape({ FVector2f(0.f, -0.32f), FVector2f(0.17f, -0.09f), FVector2f(0.f, 0.14f), FVector2f(-0.17f, -0.09f) }, Dark);
		}
		else if (Piece == Travel)
		{
			// A signpost: the post, the board with its point, the foot.
			Pen.Stroke(FVector2f(-0.14f, -0.62f), FVector2f(-0.14f, 0.54f), 0.16f, Light);
			Pen.Shape({ FVector2f(-0.36f, -0.46f), FVector2f(0.28f, -0.46f), FVector2f(0.58f, -0.22f), FVector2f(0.28f, 0.02f), FVector2f(-0.36f, 0.02f) }, Light);
			Pen.Stroke(FVector2f(-0.40f, 0.52f), FVector2f(0.12f, 0.52f), 0.12f, Light);
		}
		else
		{
			// A standing stone with its rune.
			Pen.Shape({ FVector2f(-0.30f, 0.46f), FVector2f(-0.27f, -0.36f), FVector2f(0.02f, -0.62f), FVector2f(0.28f, -0.36f), FVector2f(0.32f, 0.46f) }, Light);
			Pen.Stroke(FVector2f(-0.48f, 0.50f), FVector2f(0.50f, 0.50f), 0.14f, Light);
			Pen.Shape({ FVector2f(0.f, -0.36f), FVector2f(0.14f, -0.08f), FVector2f(0.f, 0.20f), FVector2f(-0.14f, -0.08f) }, Dark);
		}
	}

	/** The quest and the step a mark is there for: the rim shows no more than a few places of one step. */
	bool SignSameStep(const FBSUIMapMark& A, const FBSUIMapMark& B)
	{
		return !A.QuestId.IsNone() && A.QuestId == B.QuestId && A.NoteWhat == B.NoteWhat && A.MoreNotes.IsEmpty() && B.MoreNotes.IsEmpty();
	}
}

// ---------------------------------------------------------------------------------------------- where

float FBSUIMapSigns::RimReach(float Radius, const FVector2f& Way)
{
	const float Round = Radius - 11.f;
	// The plate with the zone's name lies over the ring's foot: a sign due south stands just over it.
	const float Plate = Radius - 18.f;
	return Way.Y > 0.5f ? FMath::Min(Round, Plate / Way.Y) : Round;
}

bool FBSUIMapSigns::HoldOnRim(FVector2f& Offset, float Radius)
{
	const FVector2f Way = Offset.GetSafeNormal();
	const float Reach = RimReach(Radius, Way);
	if (Offset.SizeSquared() <= Reach * Reach)
	{
		return false;
	}
	Offset = Way * Reach;
	return true;
}

void FBSUIMapSigns::LayMinimap(const UBSUISubsystem& UI, TArray<FBSUIMinimapSign>& Out)
{
	Out.Reset();
	const FBSUIModel& Model = UI.GetModel();
	const FVector2f Hero = UI.GetMapHero();
	const float Radius = UI.GetStyle().Group(TEXT("hud.minimap")).Part(TEXT("map")).GetSize().X * 0.5f;
	// (Was: its place in the order round the rim the last time; -1 for a new one.)
	struct FOnRim { FBSUIMinimapSign Sign; float Away; float Angle; float Weight; int32 Was = INDEX_NONE; };
	TArray<FOnRim, TInlineAllocator<24>> Rim;
	FBSUIMinimapSign Guide;
	if (Model.Guide.bKnown)
	{
		Guide.bGuide = true;
		Guide.At = (Model.Guide.Goal - Hero) / FMath::Max(Model.MinimapCmPerPixel, 1.f);
		Guide.Way = Guide.At.GetSafeNormal();
		Guide.bRim = HoldOnRim(Guide.At, Radius);
	}
	for (int32 Index = 0; Index < Model.Marks.Num(); ++Index)
	{
		const FBSUIMapMark& Mark = Model.Marks[Index];
		if (Model.Guide.Matches(Mark))
		{
			Guide.Mark = Guide.Mark == INDEX_NONE ? Index : Guide.Mark;
			continue;
		}
		FBSUIMinimapSign Sign;
		Sign.Mark = Index;
		if (!UI.GetMinimapMarkOffset(Mark, Sign.At, Sign.Size, &Sign.bRim))
		{
			continue;
		}
		Sign.Way = (Mark.World - Hero).GetSafeNormal();
		if (Sign.bRim)
		{
			Rim.Add(FOnRim{ Sign, static_cast<float>(FVector2f::DistSquared(Mark.World, Hero)), FMath::Atan2(Sign.Way.Y, Sign.Way.X), 1.f });
			continue;
		}
		if (Mark.Sign == EBSUIMapSign::Service
			&& Out.ContainsByPredicate([&](const FBSUIMinimapSign& Other) { return Model.Marks[Other.Mark].Piece == Mark.Piece && FVector2f::DistSquared(Other.At, Sign.At) < 64.f; }))
		{
			continue;      // two traders a step apart: one sign on the other
		}
		Out.Add(Sign);
	}
	// Of the things of one step (five shards, the people a supper goes to) the nearest shows the way, and another one only
	// where it lies in quite another direction: three at most. The chosen quest's place comes before all.
	if (Guide.bRim)
	{
		Rim.Add(FOnRim{ Guide, -1.f, FMath::Atan2(Guide.Way.Y, Guide.Way.X), 1000.f });
	}
	Rim.StableSort([](const FOnRim& A, const FOnRim& B) { return A.Away < B.Away; });
	for (int32 Index = 0; Index < Rim.Num(); ++Index)
	{
		int32 Same = 0;
		bool bBeside = false;
		for (int32 Nearer = 0; Nearer < Index; ++Nearer)
		{
			const int32 Other = Rim[Nearer].Sign.Mark;
			if (Other != INDEX_NONE && SignSameStep(Model.Marks[Other], Model.Marks[Rim[Index].Sign.Mark]))
			{
				++Same;
				bBeside |= FMath::Abs(FMath::UnwindRadians(Rim[Nearer].Angle - Rim[Index].Angle)) < FMath::DegreesToRadians(40.f);
			}
		}
		if (bBeside || Same >= 3)
		{
			Rim.RemoveAt(Index--);
		}
	}
	// Signs on the rim in nearly one direction (three quests in one far village) stand side by side round it, in their own
	// order and as near to it as can be. The chosen quest's arrow keeps its place: the others make room for it.
	const int32 Count = Rim.Num();
	UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(&UI);
	auto KeyOf = [&Model](const FOnRim& Each) { return Model.Marks.IsValidIndex(Each.Sign.Mark) ? Model.Marks[Each.Sign.Mark].Key : FName(); };
	if (Count > 1)
	{
		// The round is cut open in its widest gap, and is a line from there.
		Rim.Sort([](const FOnRim& A, const FOnRim& B) { return A.Angle != B.Angle ? A.Angle < B.Angle : A.Sign.Mark < B.Sign.Mark; });
		int32 First = 0;
		float Widest = Rim[0].Angle + 2.f * UE_PI - Rim.Last().Angle;
		for (int32 Index = 1; Index < Count; ++Index)
		{
			if (const float Gap = Rim[Index].Angle - Rim[Index - 1].Angle; Gap > Widest)
			{
				Widest = Gap;
				First = Index;
			}
		}
		for (int32 Index = 0; Index < First; ++Index)
		{
			Rim[Index].Angle += 2.f * UE_PI;
		}
		Rim.Sort([](const FOnRim& A, const FOnRim& B) { return A.Angle != B.Angle ? A.Angle < B.Angle : A.Sign.Mark < B.Sign.Mark; });
		// Neighbours that have only just passed each other keep the sides they had. Those known from the last time settle that
		// among themselves; a new one then takes its place between them by its direction.
		TArray<FOnRim, TInlineAllocator<24>> Ordered, New;
		for (FOnRim& Each : Rim)
		{
			Each.Was = Icons ? Icons->RimOrder.IndexOfByKey(KeyOf(Each)) : INDEX_NONE;
			(Each.Was == INDEX_NONE ? New : Ordered).Add(Each);
		}
		bool bSwapped = true;
		for (int32 Pass = 1; Pass < Ordered.Num() && bSwapped; ++Pass)
		{
			bSwapped = false;
			for (int32 Index = 0; Index + 1 < Ordered.Num(); ++Index)
			{
				if (Ordered[Index + 1].Was < Ordered[Index].Was && Ordered[Index + 1].Angle - Ordered[Index].Angle < FMath::DegreesToRadians(RimHold))
				{
					Ordered.Swap(Index, Index + 1);
					bSwapped = true;
				}
			}
		}
		for (const FOnRim& Each : New)
		{
			const int32 Next = Ordered.IndexOfByPredicate([&Each](const FOnRim& Other) { return Other.Angle > Each.Angle; });
			Ordered.Insert(Each, Next == INDEX_NONE ? Ordered.Num() : Next);
		}
		Rim = MoveTemp(Ordered);
		// Of all ways to keep them so far apart, the one that moves them least: what would pass its neighbour joins it, and
		// they stand round their middle.
		struct FTogether { float Middle; float Weight; int32 Count; };
		float Apart = FMath::Min(FMath::DegreesToRadians(RimApart), 2.f * UE_PI / static_cast<float>(Count));
		TArray<float, TInlineAllocator<24>> Placed;
		constexpr int32 Tries = 12;
		for (int32 Try = 0; Try <= Tries; ++Try, Apart *= 0.8f)
		{
			Apart = Try == Tries ? 0.f : Apart;      // (nothing fits: each in its own direction, one on the other)
			TArray<FTogether, TInlineAllocator<24>> Line;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Line.Add(FTogether{ Rim[Index].Angle - Apart * Index, Rim[Index].Weight, 1 });
				while (Line.Num() > 1 && Line.Last().Middle < Line.Last(1).Middle)
				{
					const FTogether Last = Line.Pop(EAllowShrinking::No);
					FTogether& Before = Line.Last();
					Before.Middle = (Before.Middle * Before.Weight + Last.Middle * Last.Weight) / (Before.Weight + Last.Weight);
					Before.Weight += Last.Weight;
					Before.Count += Last.Count;
				}
			}
			Placed.Reset();
			float Most = 0.f;
			for (const FTogether& Each : Line)
			{
				for (int32 Within = 0; Within < Each.Count; ++Within)
				{
					const int32 Index = Placed.Add(Each.Middle + Apart * Placed.Num());
					Most = FMath::Max(Most, FMath::Abs(Placed[Index] - Rim[Index].Angle));
				}
			}
			// (The last and the first are neighbours too, over the cut.)
			if (Most <= FMath::DegreesToRadians(RimAside) && Placed[0] + 2.f * UE_PI - Placed.Last() >= Apart - KINDA_SMALL_NUMBER)
			{
				break;
			}
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!Rim[Index].Sign.bGuide)
			{
				const FVector2f Way(FMath::Cos(Placed[Index]), FMath::Sin(Placed[Index]));
				Rim[Index].Sign.At = Way * RimReach(Radius, Way);
			}
		}
	}
	if (Icons)
	{
		Icons->RimOrder.Reset();
		for (const FOnRim& Each : Rim)
		{
			Icons->RimOrder.Add(KeyOf(Each));
		}
	}
	for (const FOnRim& Each : Rim)
	{
		if (!Each.Sign.bGuide)
		{
			Out.Add(Each.Sign);
		}
	}
	// Under the others: the services, then who waits or has something later, then what is on offer, then what a quest wants.
	auto Rank = [&Model](const FBSUIMinimapSign& Sign)
	{
		switch (Model.Marks[Sign.Mark].Sign)
		{
		case EBSUIMapSign::Service: return 0;
		case EBSUIMapSign::Later: return 1;
		case EBSUIMapSign::Waits: return 2;
		case EBSUIMapSign::Offer: return 3;
		default: return Sign.bRim ? 5 : 4;
		}
	};
	Out.StableSort([&Rank](const FBSUIMinimapSign& A, const FBSUIMinimapSign& B) { return Rank(A) < Rank(B); });
	if (Guide.bGuide)
	{
		Out.Add(Guide);
	}
}

FVector2f FBSUIMapSigns::RimPointWay(const FBSUIMinimapSign& Sign, float Radius)
{
	return (Sign.Way * (Radius + 4.f) - Sign.At).GetSafeNormal();
}

// ---------------------------------------------------------------------------------------------- what

float FBSUIMapSigns::HalfOf(const FBSUIMapMark& Mark)
{
	switch (Mark.Sign)
	{
	case EBSUIMapSign::Offer: return 16.f;
	case EBSUIMapSign::HandIn: return 13.5f;
	case EBSUIMapSign::Goal: return 15.f;
	case EBSUIMapSign::Waits: return 11.f;
	case EBSUIMapSign::Later: return 11.5f;
	default: return 12.f;
	}
}

bool FBSUIMapSigns::Covers(const FBSUIMapMark& Mark, const FVector2f& From, float Size)
{
	const float Half = HalfOf(Mark) * Size;
	return Mark.Sign == EBSUIMapSign::Goal || Mark.Sign == EBSUIMapSign::Offer || Mark.Sign == EBSUIMapSign::Later
		? FMath::Abs(From.X) / 0.8f + FMath::Abs(From.Y) <= Half : From.SizeSquared() <= Half * Half;
}

void FBSUIMapSigns::Paint(FBSUIPaint& Paint, const FBSUIMapMark& Mark, const FVector2f& At, float Size, float Fade)
{
	FSignPen Pen(At, HalfOf(Mark) * Size, Fade);
	static const FLinearColor NoQuest[1] = { SignGold };
	const TConstArrayView<FLinearColor> Colours = Mark.Colours.IsEmpty() ? MakeArrayView(NoQuest) : TConstArrayView<FLinearColor>(Mark.Colours);
	switch (Mark.Sign)
	{
	case EBSUIMapSign::Goal:
		Pen.Diamond(0.82f, 1.f, SignInk);
		Pen.Diamond(0.72f, 0.88f, SignWhite);
		for (int32 Index = 0; Index < Colours.Num(); ++Index)
		{
			Pen.DiamondShare(0.60f, 0.735f, Index, Colours.Num(), Colours[Index]);
		}
		if (Colours.Num() == 1)
		{
			// A cut stone: its upper left face in the light, its lower right one in the shade.
			Pen.Shape({ FVector2f(0.f, -0.735f), FVector2f(0.f, 0.f), FVector2f(-0.60f, 0.f) }, SignMix(Colours[0], SignWhite, 0.45f));
			Pen.Shape({ FVector2f(0.f, 0.735f), FVector2f(0.f, 0.f), FVector2f(0.60f, 0.f) }, SignMix(Colours[0], SignInk, 0.38f));
		}
		break;
	case EBSUIMapSign::HandIn:
		Pen.Disc(FVector2f::ZeroVector, 1.f, SignInk);
		Pen.Disc(FVector2f::ZeroVector, 0.89f, SignWhite);
		for (int32 Index = 0; Index < Colours.Num(); ++Index)
		{
			Pen.DiscShare(0.77f, Index, Colours.Num(), Colours[Index]);
		}
		Pen.Question(SignInk);
		break;
	case EBSUIMapSign::Offer:
		Pen.Diamond(0.80f, 1.f, SignInk);
		Pen.Diamond(0.71f, 0.885f, SignGold);
		Pen.Shape({ FVector2f(0.f, -0.885f), FVector2f(0.f, 0.f), FVector2f(-0.71f, 0.f) }, SignGoldLight);
		Pen.Exclamation(SignInk);
		break;
	case EBSUIMapSign::Waits:
		Pen.Disc(FVector2f::ZeroVector, 1.f, SignInk);
		if (Mark.Colours.IsEmpty())
		{
			Pen.Disc(FVector2f::ZeroVector, 0.89f, SignGrey);
		}
		for (int32 Index = 0; Index < Mark.Colours.Num(); ++Index)
		{
			Pen.DiscShare(0.89f, Index, Mark.Colours.Num(), Mark.Colours[Index]);
		}
		Pen.Disc(FVector2f::ZeroVector, 0.68f, SignGreyDark);
		Pen.Question(SignGreyLight);
		break;
	case EBSUIMapSign::Later:
		Pen.Diamond(0.80f, 1.f, SignInk);
		Pen.Diamond(0.70f, 0.87f, SignGrey);
		Pen.Exclamation(SignGreyDark);
		break;
	default:
		{
			// A destination not reached yet is dark (travel-001).
			const float Light = Mark.bDim ? 0.28f : 1.f;
			Pen.Disc(FVector2f::ZeroVector, 1.f, SignInk);
			Pen.Disc(FVector2f::ZeroVector, 0.91f, SignMix(SignInk, SignGold, Light));
			Pen.Disc(FVector2f::ZeroVector, 0.77f, SignNavy);
			SignGlyph(Pen, Mark.Piece, SignMix(SignInk, SignGoldLight, Light), SignNavy);
			break;
		}
	}
	Pen.Draw(Paint);
}

void FBSUIMapSigns::PaintRimPoint(FBSUIPaint& Paint, const FVector2f& At, const FVector2f& Way, float Half, const FLinearColor& Colour, float Fade)
{
	FSignPen Pen(At, 1.f, Fade);
	const FVector2f Side(-Way.Y, Way.X);
	Pen.Shape({ Way * (Half + 9.f), Way * (Half - 1.f) + Side * 8.f, Way * (Half - 1.f) - Side * 8.f }, SignInk);
	Pen.Shape({ Way * (Half + 6.5f), Way * Half + Side * 5.5f, Way * Half - Side * 5.5f }, Colour);
	Pen.Draw(Paint);
}

void FBSUIMapSigns::PaintHero(FBSUIPaint& Paint, const FVector2f& At, float Yaw, float Radius)
{
	const FLinearColor Sky(0.19f, 0.84f, 1.f);
	Paint.Glow(At, FVector2f(Radius, Radius) * 1.65f, SignInk, FLinearColor(0.f, 0.38f, 0.62f, 0.f));
	FSignPen Pen(At, Radius, 1.f);
	Pen.Disc(FVector2f::ZeroVector, 1.f + 1.5f / Radius, SignInk);
	Pen.Disc(FVector2f::ZeroVector, 1.f, Sky);
	Pen.Disc(FVector2f::ZeroVector, 1.f - 2.f / Radius, FLinearColor(0.006f, 0.024f, 0.06f));
	// The arrow is drawn pointing up (north) and turned to the hero's facing.
	float Sine = 0.f, Cosine = 1.f;
	FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(Yaw + 90.f));
	auto Turned = [Sine, Cosine](float X, float Y) { return FVector2f(X * Cosine - Y * Sine, X * Sine + Y * Cosine); };
	// Each half twice: the ink round it, a little larger; then its own light, the left half's lying a little under the right.
	for (const float Sign : { -1.f, 1.f })
	{
		Pen.Shape({ Turned(0.f, -1.16f), Turned(Sign * 0.92f, 0.94f), Turned(0.f, 0.56f), Turned(Sign * -0.06f, -0.2f) }, SignInk);
	}
	Pen.Shape({ Turned(0.05f, -0.90f), Turned(-0.67f, 0.70f), Turned(0.05f, 0.36f) }, FLinearColor(1.f, 0.90f, 0.62f));
	Pen.Shape({ Turned(0.f, -0.92f), Turned(0.67f, 0.70f), Turned(0.f, 0.37f) }, FLinearColor(0.96f, 0.62f, 0.22f));
	Pen.Draw(Paint);
}

void FBSUIMapSigns::PaintMember(FBSUIPaint& Paint, const FVector2f& At, float Radius, const FLinearColor& Colour, float Fade)
{
	FSignPen Pen(At, Radius, Fade);
	Pen.Disc(FVector2f::ZeroVector, 1.f, SignInk);
	Pen.Disc(FVector2f::ZeroVector, 0.84f, SignWhite);
	Pen.Disc(FVector2f::ZeroVector, 0.62f, Colour);
	Pen.Draw(Paint);
}

void FBSUIMapSigns::PaintTick(FBSUIPaint& Paint, const FVector2f& At, float Half, const FLinearColor& Colour)
{
	FSignPen Pen(At, Half, 1.f);
	const FVector2f Path[3] = { FVector2f(-0.82f, 0.02f), FVector2f(-0.24f, 0.62f), FVector2f(0.86f, -0.66f) };
	Pen.Bent(MakeArrayView(Path), 0.62f, SignInk);
	Pen.Bent(MakeArrayView(Path), 0.34f, Colour);
	Pen.Draw(Paint);
}
