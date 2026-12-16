// Name plates and speech bubbles over the world. The target and party hold their head positions.
// Other plates take the lowest free level in camera-depth order.

#include "SBSHud.h"
#include "BSUIIcons.h"
#include "BSText.h"
#include "BSUIProjector.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/**
	 * A name on a plate: the type plate.name with the interface's heavy outline (ui_tokens.json, shadow
	 * "outline.heavy": two pixels of ink and a deeper shadow, as combat's numbers), so that a creature's red name reads
	 * against trees and sky (task bag-001; until then the light "outline" of one pixel).
	 */
	FBSUITypeStyle PlateNameType(const FBSUIStyle& Style)
	{
		return Style.Outlined(Style.Type(TEXT("plate.name")), 2);
	}

	/** One type in the sizes of this frame's plates: each size made once, not for every plate. */
	struct FPlateTypes
	{
		const FBSUIStyle& Style;
		const FBSUITypeStyle& Base;
		TArray<TPair<float, FBSUITypeStyle>, TInlineAllocator<8>> Made;

		FPlateTypes(const FBSUIStyle& InStyle, const FBSUITypeStyle& InBase) : Style(InStyle), Base(InBase) {}

		/** (The answer is good until the next question: a new size may move the others.) */
		const FBSUITypeStyle& At(float Scale)
		{
			for (const TPair<float, FBSUITypeStyle>& Each : Made)
			{
				if (Each.Key == Scale)
				{
					return Each.Value;
				}
			}
			return Made.Emplace_GetRef(Scale, Style.Scaled(Base, Scale)).Value;
		}
	};

	float PlateClamp01(float Value)
	{
		return FMath::Clamp(Value, 0.f, 1.f);
	}

	FName PlateRelationColor(EBSUnitRelation Relation)
	{
		switch (Relation)
		{
		case EBSUnitRelation::Player: return TEXT("who.player");
		case EBSUnitRelation::Party: return TEXT("who.party");
		case EBSUnitRelation::Npc: return TEXT("who.npc");
		case EBSUnitRelation::Neutral: return TEXT("who.neutral");
		case EBSUnitRelation::Hostile: return TEXT("who.hostile");
		case EBSUnitRelation::Dead: return TEXT("who.dead");
		default: return TEXT("who.player");
		}
	}

	/** Break a text into rows no wider than Width; at most MaxRows, the last ending in an ellipsis if text is left over
	 *  (MaxRows 0 or less: every row, nothing cut). */
	void BubbleRows(const FString& Text, const FSlateFontInfo& Font, float Width, float Scale, int32 MaxRows, TArray<FString>& OutRows)
	{
		OutRows.Reset();
		// Broken where WrapText breaks: at spaces, and between the characters of Chinese and Japanese (lang-002).
		TArray<FString> Words;
		TArray<bool> Spaced;
		FBSUIPaint::BreakPieces(Text, Words, Spaced);
		FString Row;
		for (int32 Index = 0; Index < Words.Num(); ++Index)
		{
			const FString Try = Row.IsEmpty() ? Words[Index] : Row + (Spaced[Index] ? TEXT(" ") : TEXT("")) + Words[Index];
			if (Row.IsEmpty() || FBSUIPaint::MeasureAtScale(Try, Font, Scale) <= Width)
			{
				Row = Try;
				continue;
			}
			if (MaxRows > 0 && OutRows.Num() + 1 >= MaxRows)
			{
				Row += TEXT("\u2026");
				FBSUIPaint::NoteCut(Text, true);
				break;
			}
			OutRows.Add(Row);
			Row = Words[Index];
		}
		if (!Row.IsEmpty())
		{
			OutRows.Add(Row);
		}
	}

	bool BoxesMeet(const FBox2f& A, const FBox2f& B, const FVector2f& Gap)
	{
		return A.Min.X - Gap.X < B.Max.X && B.Min.X - Gap.X < A.Max.X && A.Min.Y - Gap.Y < B.Max.Y && B.Min.Y - Gap.Y < A.Max.Y;
	}

	/** How much of a box lies under any of the others, in square pixels: the area the others cover inside it, each
	 *  pixel once (two that overlap each other are not counted twice). */
	template <typename BoxList>
	float AreaUnder(const FBox2f& Box, const BoxList& Others)
	{
		TArray<FBox2f, TInlineAllocator<8>> Parts;
		for (const FBox2f& Other : Others)
		{
			const FVector2f Min(FMath::Max(Box.Min.X, Other.Min.X), FMath::Max(Box.Min.Y, Other.Min.Y));
			const FVector2f Max(FMath::Min(Box.Max.X, Other.Max.X), FMath::Min(Box.Max.Y, Other.Max.Y));
			if (Max.X > Min.X && Max.Y > Min.Y)
			{
				Parts.Add(FBox2f(Min, Max));
			}
		}
		if (Parts.Num() == 0)
		{
			return 0.f;
		}
		if (Parts.Num() == 1)
		{
			return (Parts[0].Max.X - Parts[0].Min.X) * (Parts[0].Max.Y - Parts[0].Min.Y);
		}
		// A sweep from left to right: between two neighbouring edges the parts that span the strip are the same, and
		// their heights, laid in order, are joined where they meet (each pixel once; k parts cost about k * k).
		TArray<float, TInlineAllocator<16>> Xs;
		for (const FBox2f& Part : Parts)
		{
			Xs.Add(Part.Min.X);
			Xs.Add(Part.Max.X);
		}
		Xs.Sort();
		Parts.Sort([](const FBox2f& A, const FBox2f& B) { return A.Min.Y < B.Min.Y; });
		float Area = 0.f;
		for (int32 X = 0; X + 1 < Xs.Num(); ++X)
		{
			const float Width = Xs[X + 1] - Xs[X];
			if (Width <= 0.f)
			{
				continue;
			}
			float Covered = 0.f;
			float From = 0.f, To = 0.f;
			bool bOpen = false;
			for (const FBox2f& Part : Parts)       // in the order of their upper edges
			{
				// (Every edge is one of the strips' own: a part spans a strip or lies beside it.)
				if (Part.Min.X > Xs[X] || Part.Max.X < Xs[X + 1])
				{
					continue;
				}
				if (bOpen && Part.Min.Y <= To)
				{
					To = FMath::Max(To, Part.Max.Y);
					continue;
				}
				Covered += bOpen ? To - From : 0.f;
				From = Part.Min.Y;
				To = Part.Max.Y;
				bOpen = true;
			}
			Covered += bOpen ? To - From : 0.f;
			Area += Width * Covered;
		}
		return Area;
	}

	FBox2f MovedUp(const FBox2f& Box, float Lift)
	{
		return FBox2f(FVector2f(Box.Min.X, Box.Min.Y - Lift), FVector2f(Box.Max.X, Box.Max.Y - Lift));
	}

	// Include the saddle, shield and worn equipment. The mounted rider has artificially enlarged render
	// bounds for culling; those extra metres are clear space in the picture.
	FBox2f HeroScreenBounds(const APlayerController& Controller, const FBSUIProjector& Project, float PixelsToLocal, const FVector& Eye, const FVector& Forward)
	{
		FBox2f ScreenBounds(ForceInit);
		const APawn* Hero = Controller.GetPawn();
		if (!Hero || Hero->IsHidden())
		{
			return ScreenBounds;
		}
		FBox Body(ForceInit);
		for (const UActorComponent* Component : Hero->GetComponents())
		{
			const UMeshComponent* Mesh = Cast<UMeshComponent>(Component);
			if (!Mesh || !Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame || Mesh->Bounds.SphereRadius <= 0.f)
			{
				continue;
			}
			if (Mesh->bUseAttachParentBound)
			{
				// Its bounds are its parent's (the parts and pieces of the modular bodies take the body's): nothing of its own.
				continue;
			}
			const USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Mesh);
			if (Skinned && !Skinned->GetPhysicsAsset() && Skinned->GetNumComponentSpaceTransforms() > 0)
			{
				// No physics asset to follow the pose (the bodies since the swap, armour-swap-001): its render bounds are
				// the whole body in its bind pose, arms out, with the cloak and room to move (Tools/Heroes/
				// ue_import_heroes.py), far wider than the hero in the picture; with them every name beside him was put
				// away. The pose's own joints instead, with the flesh around them.
				constexpr double Flesh = 15.0;
				FBox Joints(ForceInit);
				const FTransform& ToWorld = Skinned->GetComponentTransform();
				for (const FTransform& Bone : Skinned->GetComponentSpaceTransforms())
				{
					Joints += ToWorld.TransformPosition(Bone.GetLocation());
				}
				if (Joints.IsValid)
				{
					Body += Joints.ExpandBy(Flesh);
					continue;
				}
			}
			const FVector Extent = Mesh->Bounds.BoxExtent / FMath::Max(Mesh->BoundsScale, 1.f);
			Body += FBox(Mesh->Bounds.Origin - Extent, Mesh->Bounds.Origin + Extent);
		}
		if (Body.IsValid)
		{
			auto Include = [&](const FVector& P)
			{
				FVector2D Pixel;
				if (Project.ToScreen(P, Pixel))
				{
					ScreenBounds += FVector2f(Pixel) * PixelsToLocal;
				}
			};
			FVector Corners[8];
			double Depths[8];
			constexpr double Near = 1.0;
			for (int32 I = 0; I < 8; ++I)
			{
				Corners[I] = FVector(I & 1 ? Body.Max.X : Body.Min.X, I & 2 ? Body.Max.Y : Body.Min.Y, I & 4 ? Body.Max.Z : Body.Min.Z);
				Depths[I] = FVector::DotProduct(Corners[I] - Eye, Forward);
				if (Depths[I] >= Near)
				{
					Include(Corners[I]);
				}
				// When a wall pushes the camera into the rider, include the visible ends of clipped edges.
				for (int32 Axis = 1; Axis <= 4; Axis <<= 1)
				{
					const int32 J = I ^ Axis;
					if (J < I && (Depths[I] >= Near) != (Depths[J] >= Near))
					{
						Include(FMath::Lerp(Corners[I], Corners[J], (Near - Depths[I]) / (Depths[J] - Depths[I])));
					}
				}
			}
		}
		return ScreenBounds;
	}
}

void SBSWorldLayer::LayOut(FBSUIPaint& Paint, const FBSUIModel& Model, APlayerController* Controller, float PixelsToLocal, bool bPlates, bool bBubbles) const
{
	LastPixelsToLocal = PixelsToLocal;
	const UBSUISubsystem* Subsystem = Owner.Get();
	const UBSUISettings* Settings = Subsystem->GetSettings();
	FBSUIStyle& Style = Paint.Style;
	const FVector2f Screen = Model.DesignSize;

	const double PreviousPaint = LaidOutAt;
	const bool bNewFrame = Model.Now != PreviousPaint;
	const float Step = LaidOutAt < 0.0 ? 0.f : FMath::Clamp(static_cast<float>(Model.Now - LaidOutAt), 0.f, 0.1f);
	LaidOutAt = Model.Now;
	const float FadeStep = Step / FMath::Max(Settings->NameplateFadeSeconds, 0.01f);

	const FBSUIProjector Project(Controller);
	PlateItems.Reset();
	int32 BubbleCount = 0;
	Covers.Reset();
	Hits.Reset();
	PlatesDrawn = 0;

	// ---------------------------------------------------------------- what lies over plates: the title in the middle
	if (bPlates)
	{
		BSUIBannerBoxes(Paint, Model, Screen, BannerBoxes);
		for (const FBox2f& Box : BannerBoxes)
		{
			FCover Cover;
			Cover.Box = Box;
			Cover.Kind = 2;
			Covers.Add(Cover);
		}
		// And the open windows: their plates let the world through a little, and a name under one read through it.
		if (const TSharedPtr<SBSHudRoot> HudRoot = Subsystem->GetRoot())
		{
			HudRoot->GetWindowBoxes(Paint, Model, WindowBoxes);
			for (const FBox2f& Box : WindowBoxes)
			{
				FCover Cover;
				Cover.Box = Box;
				Cover.Kind = 7;
				Covers.Add(Cover);
			}
		}
	}

	// ---------------------------------------------------------------- bubbles: who speaks, and how large
	if (bBubbles)
	{
		const FBSUIGroup& Group = Style.Group(TEXT("world.bubble"));
		const FBSUITypeStyle& Body = Style.Type(TEXT("body"));
		const float MaxWidth = (Group.Size.X > 0.f ? Group.Size.X : 260.f) - 24.f;
		const float Scale = Paint.GetScale();
		// A bubble keeps its width and grows as tall as its line is long. Until then it had three rows and the rest was dots. The
		// limit left is the picture itself: no bubble is taller than six tenths of it.
		// (Four fifths of the picture's height: the longest line of the game needs ten rows in the second language, a
		// third of a 1080 picture. The limit is only what keeps a bubble on the screen; the counter of cut texts
		// says so if a line ever meets it.)
		const int32 MostRows = FMath::Max(3, FMath::FloorToInt32((Screen.Y * 0.8f - 14.f) / FMath::Max(Body.LinePx, 1.f)));
		FVector BubbleEye;
		FRotator BubbleView;
		Controller->GetPlayerViewPoint(BubbleEye, BubbleView);
		for (int32 Index = 0; Index < Model.Bubbles.Num(); ++Index)
		{
			const FBSUIBubble& Bubble = Model.Bubbles[Index];
			const AActor* Speaker = Bubble.Speaker.Get();
			if (!Speaker)
			{
				continue;
			}
			// Fades in over 0.14 s, holds, fades out over 0.3 s.
			const float Age = static_cast<float>(Model.Now - Bubble.Start);
			float Alpha = PlateClamp01(Age / 0.14f) * (1.f - PlateClamp01((Age - Bubble.HoldSeconds) / 0.3f));
			// Somebody the world hides has no bubble on the wall either: it goes with his plate.
			for (const FBSUIPlate& Plate : Model.Plates)
			{
				if (Plate.Actor.Get() == Speaker)
				{
					Alpha *= Plate.Sight;
					break;
				}
			}
			if (Alpha <= 0.01f)
			{
				continue;
			}
			FVector Origin, Extent;
			Speaker->GetActorBounds(true, Origin, Extent);
			const FVector Head = Speaker->GetActorLocation() + FVector(0.0, 0.0, Extent.Z + 30.0);
			FVector2D Pixel;
			if (!Project.ToScreen(Head, Pixel))
			{
				continue;
			}
			if (BubbleCount == BubbleBoxes.Num())
			{
				BubbleBoxes.AddDefaulted();
			}
			FBubbleBox& Made = BubbleBoxes[BubbleCount++];
			Made.Bubble = Index;
			if (Made.Speaker != Speaker)
			{
				Made.Side = 0;
				Made.SidePart = NAME_None;
			}
			Made.Speaker = Speaker;
			Made.Alpha = Alpha;
			Made.Depth = static_cast<float>(FVector::Dist(BubbleEye, Head));
			Made.bPlaced = Made.bHasPlate = false;
			Made.At = FVector2f(static_cast<float>(Pixel.X) * PixelsToLocal, static_cast<float>(Pixel.Y) * PixelsToLocal);
			// The words are broken into rows in the player's language: a row of a broken text is no text a translation knows.
			const FString Words = FBSText::Tr(Bubble.Text);
			if (Made.Text != Words || !(Made.Font == Body.Font) || Made.WrapWidth != MaxWidth || Made.WrapScale != Scale || Made.LineHeight != Body.LinePx)
			{
				Made.Text = Words;
				Made.Font = Body.Font;
				Made.WrapWidth = MaxWidth;
				Made.WrapScale = Scale;
				Made.LineHeight = Body.LinePx;
				BubbleRows(Words, Body.Font, MaxWidth, Scale, MostRows, Made.Rows);
				float TextWidth = 0.f;
				for (const FString& Row : Made.Rows)
				{
					TextWidth = FMath::Max(TextWidth, FBSUIPaint::MeasureAtScale(Row, Body.Font, Scale));
				}
				Made.Size = FVector2f(TextWidth + 24.f, Made.Rows.Num() * Body.LinePx + 14.f);
			}
		}
	}
	BubbleBoxes.SetNum(BubbleCount, EAllowShrinking::No);

	// What a bubble keeps out of: every part of the interface that draws on this frame (the unit frames, the bars, the
	// minimap, the tracker's rows, the chat, a toast, the red line, the help line, the open windows) and the words of
	// the title in the middle. The first play of 22 Nov (frames 108, 109, 115, 209): a person who stands close and high
	// in the picture spoke under the target's frame and under "Quest accepted".
	KeepOut.Reset();
	FirstBubbleSide = -1;
	FirstBubblePart = NAME_None;
	if (BubbleCount > 0)
	{
		if (const TSharedPtr<SBSHudRoot> HudRoot = Subsystem->GetRoot())
		{
			HudRoot->GetKeepOut(Paint, Model, KeepOut);
		}
		if (!bPlates)
		{
			BSUIBannerBoxes(Paint, Model, Screen, BannerBoxes);
		}
		static const FName BannerPart(TEXT("banner"));
		for (const FBox2f& Box : BannerBoxes)
		{
			KeepOut.Add(TPair<FName, FBox2f>(BannerPart, Box));
		}
	}

	// A bubble's place: over its speaker's plate where that is drawn, over his head otherwise; inside the picture's edge;
	// aside from a frame, a toast or a window it would lie on (AvoidFrames).
	const FVector2f Tail = Style.Piece(TEXT("bubble_tail")).Size;
	auto PlaceBubble = [this, &Model, &Tail, &Screen](FBubbleBox& Made, const FBox2f* PlateBox)
	{
		const FBSUIBubble& Bubble = Model.Bubbles[Made.Bubble];
		// Above the name plate (about 40 pixels of name and guild), the tail under the middle.
		Made.Bottom = PlateBox ? FMath::Min(PlateBox->Min.Y - 8.f, Made.At.Y - 14.f) : Made.At.Y - (Bubble.bOverPlate ? 46.f : 14.f);
		Made.Box = FBox2f(FVector2f(Made.At.X - Made.Size.X * 0.5f, Made.Bottom - Made.Size.Y), FVector2f(Made.At.X + Made.Size.X * 0.5f, Made.Bottom));
		Made.TailX = Made.At.X;
		// A speaker who stands in the picture near its edge: his bubble is moved inside the edge (its words were cut
		// off there), and the tail stays under him as far as the bubble reaches. Somebody outside the picture keeps
		// his bubble outside with him.
		const float Edge = 8.f;
		if (Made.At.X >= 0.f && Made.At.X <= Screen.X && Made.At.Y >= 0.f && Made.At.Y <= Screen.Y && Made.Size.X + 2.f * Edge <= Screen.X)
		{
			FVector2f Move = FVector2f::ZeroVector;
			Move.X = Made.Box.Min.X < Edge ? Edge - Made.Box.Min.X : Made.Box.Max.X > Screen.X - Edge ? Screen.X - Edge - Made.Box.Max.X : 0.f;
			Move.Y = Made.Box.Min.Y < Edge ? Edge - Made.Box.Min.Y : 0.f;
			if (Move.Y > 0.f && Made.bOwnMarker && Made.Box.Max.Y + Move.Y > Made.OwnMarker.Min.Y - 2.f)
			{
				// A tall bubble near the picture's top would come down on its own speaker's marker: it stands beside
				// the marker, on the side with more room.
				const float Right = Made.OwnMarker.Max.X + 6.f;
				const float Left = Made.OwnMarker.Min.X - 6.f - Made.Size.X;
				if (Right + Made.Size.X <= Screen.X - Edge)
				{
					Move.X = Right - Made.Box.Min.X;
				}
				else if (Left >= Edge)
				{
					Move.X = Left - Made.Box.Min.X;
				}
			}
			if (!Move.IsNearlyZero(0.01f))
			{
				Made.Box = FBox2f(Made.Box.Min + Move, Made.Box.Max + Move);
				Made.Bottom += Move.Y;
				Made.TailX = FMath::Clamp(Made.At.X, Made.Box.Min.X + 12.f + Tail.X * 0.5f, Made.Box.Max.X - 12.f - Tail.X * 0.5f);
				++BubblesMovedInside;
			}
			if (Made.Box.Min.X < -0.5f || Made.Box.Max.X > Screen.X + 0.5f || Made.Box.Min.Y < -0.5f)
			{
				++BubblesAcrossTheEdge;
			}
		}
		Made.bTail = true;
		Made.bPlaced = AvoidFrames(Made, Screen, Tail);
		if (FirstBubbleSide < 0)
		{
			FirstBubbleSide = Made.bPlaced ? Made.Side : 5;
			FirstBubblePart = Made.SidePart;
		}
	};

	// When every bubble has its place: two speakers who stand close together in the picture. The farther one's bubble
	// goes up over the nearer one's, as far as it must and no farther, so that no bubble lies on another's words (a
	// tall bubble covers a neighbour no more than it has to). A bubble that has gone up has no tail: its speaker is
	// under the bubble below it. Then the bubbles are what a name plate is not drawn under.
	auto SettleBubbles = [this, &Tail]()
	{
		TArray<FBubbleBox*, TInlineAllocator<16>> Order;
		for (FBubbleBox& Made : BubbleBoxes)
		{
			if (Made.bPlaced)
			{
				Order.Add(&Made);
			}
		}
		Order.Sort([](const FBubbleBox& A, const FBubbleBox& B) { return A.Depth < B.Depth; });
		const FVector2f Apart(4.f, 4.f);
		for (int32 Index = 1; Index < Order.Num(); ++Index)
		{
			FBubbleBox& Made = *Order[Index];
			// (As many passes as there are nearer bubbles: each lift may bring it against one more of them.)
			for (int32 Pass = 0; Pass <= Index; ++Pass)
			{
				bool bMoved = false;
				for (int32 Other = 0; Other < Index; ++Other)
				{
					const FBubbleBox& Near = *Order[Other];
					if (!BoxesMeet(Made.Box, Near.Box, Apart))
					{
						continue;
					}
					const float Up = Made.Box.Max.Y - (Near.Box.Min.Y - 6.f);
					if (Up <= 0.f || Made.Box.Min.Y - Up < 8.f)
					{
						continue;   // no room over it in the picture: it stays where it is
					}
					Made.Box = MovedUp(Made.Box, Up);
					Made.Bottom -= Up;
					Made.bTail = false;
					bMoved = true;
				}
				if (!bMoved)
				{
					break;
				}
			}
		}
		for (const FBubbleBox& Made : BubbleBoxes)
		{
			if (!Made.bPlaced)
			{
				continue;
			}
			FCover Cover;
			Cover.Box = FBox2f(Made.Box.Min, FVector2f(Made.Box.Max.X, Made.Box.Max.Y + (Made.bTail ? Tail.Y : 0.f)));
			Cover.Kind = 1;
			// A bubble moved down from a frame may lie on its own speaker's name: that name is not drawn under it either.
			Cover.Speaker = Made.Side == 3 ? nullptr : Made.Speaker;
			Covers.Add(Cover);
		}
	};

	if (!bPlates)
	{
		for (FBubbleBox& Made : BubbleBoxes)
		{
			PlaceBubble(Made, nullptr);
		}
		SettleBubbles();
		return;
	}

	// ---------------------------------------------------------------- plates: who is in the picture, and how large
	const FBSUIGroup& Group = Style.Group(TEXT("world.nameplate"));
	const FBox2f NameRow = Group.Part(TEXT("name"));
	const FBox2f SubRow = Group.Part(TEXT("sub"));
	const FBox2f HealthRow = Group.Part(TEXT("health"));
	const FBSUITypeStyle NameType = PlateNameType(Style);
	const FBSUITypeStyle& SubType = Style.Type(TEXT("plate.sub"));
	const float ShrinkSpan = FMath::Max(Settings->NameplateShrinkEnd - Settings->NameplateShrinkStart, 1.f);
	const int32 FullPixels = FMath::Max(FMath::RoundToInt32(NameType.SizePx), 1);
	const int32 FarPixels = FMath::Clamp(FMath::RoundToInt32(NameType.SizePx * Settings->NameplateFarScale), 1, FullPixels);
	const FBox2f Viewport(FVector2f::ZeroVector, Screen);
	FVector Eye;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(Eye, ViewRotation);
	const FVector Forward = ViewRotation.Vector();
	// The icons over the world have their own places and their own rules (BSUIIcons.h): a name goes over its unit's icon.
	UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(Subsystem);
	if (Icons)
	{
		Icons->LayOut(Model, *Settings, *Controller, Project, PixelsToLocal);
	}
	FPlateTypes NameTypes(Style, NameType);
	FPlateTypes SubTypes(Style, SubType);

	for (int32 Index = 0; Index < Model.Plates.Num(); ++Index)
	{
		const FBSUIPlate& Plate = Model.Plates[Index];
		const FBSUIWorldIcon* Icon = Icons ? Icons->Find(Plate.Key) : nullptr;
		Icon = Icon && Icon->bInPicture ? Icon : nullptr;
		// A name shows as far as everybody's, with an icon or without; farther only where its unit says so and has no icon,
		// or is seen from much farther than icons are (a landing ring).
		const float FadeEnd = Plate.bIsTarget ? Settings->NameplateTargetDistance
			: !Plate.Info.Marker.IsNone() && Plate.Info.VisibleDistance <= Settings->WorldIconHideDistance * 1.5f ? Settings->NameplateFadeEnd
			: (Plate.Info.VisibleDistance > 0.f ? Plate.Info.VisibleDistance : Settings->NameplateFadeEnd);
		const float FadeStart = FMath::Max(FadeEnd - (Settings->NameplateFadeEnd - Settings->NameplateFadeStart), 0.f);
		const float Far = Plate.bIsTarget ? 0.f : PlateClamp01((Plate.Distance - Settings->NameplateShrinkStart) / ShrinkSpan);
		const float Alpha = (1.f - PlateClamp01((Plate.Distance - FadeStart) / FMath::Max(FadeEnd - FadeStart, 1.f)))
			* FMath::Lerp(1.f, Settings->NameplateFarAlpha, Far) * Plate.Sight;
		if (Alpha <= 0.01f)
		{
			continue;
		}
		FVector2D Pixel;
		if (!Project.ToScreen(Plate.Info.WorldLocation, Pixel))
		{
			continue;
		}
		const FVector2f At(static_cast<float>(Pixel.X) * PixelsToLocal, static_cast<float>(Pixel.Y) * PixelsToLocal);
		if (At.X < -100.f || At.X > Screen.X + 100.f || At.Y < -20.f || At.Y > Screen.Y + 80.f)
		{
			continue;
		}

		FPlateItem Item;
		Item.Plate = Index;
		Item.Key = Plate.Key;
		Item.At = At;
		Item.Alpha = Alpha;
		FPlateSlot& Slot = Slots.FindOrAdd(Item.Key);
		Item.bNew = Slot.Seen != PreviousPaint && Slot.Seen < Model.Now - 0.5;
		if (Item.bNew)
		{
			Slot = FPlateSlot();
		}
		Slot.Seen = Model.Now;

		// Its letters' height: full near, a pixel less at a time with distance (a size is kept until the distance is
		// well into the next one's: no hopping between two sizes). The target's plate is a little larger.
		const float WantedPixels = FMath::Lerp(static_cast<float>(FullPixels), static_cast<float>(FarPixels), Far);
		if (Slot.Pixels <= 0 || FMath::Abs(WantedPixels - static_cast<float>(Slot.Pixels)) > 0.75f)
		{
			Slot.Pixels = FMath::RoundToInt32(WantedPixels);
		}
		Item.Scale = Plate.bIsTarget ? 1.15f : static_cast<float>(Slot.Pixels) / static_cast<float>(FullPixels);
		Item.SubScale = Plate.bIsTarget ? 1.15f : FMath::Max(FMath::RoundToFloat(SubType.SizePx * Item.Scale), 1.f) / FMath::Max(SubType.SizePx, 1.f);

		// The line under the name: a guild's only near, a role further; the target's always.
		Item.SubAlpha = 0.f;
		if (!Plate.Info.SubLine.IsEmpty() || !Plate.ServiceGlyph.IsNone())
		{
			const float Reach = Plate.Info.bSubLineIsGuild ? Settings->NameplateGuildDistance : Settings->NameplateRoleDistance;
			Item.SubAlpha = Plate.bIsTarget ? 1.f : 1.f - PlateClamp01((Plate.Distance - Reach * 0.8f) / FMath::Max(Reach * 0.2f, 1.f));
		}
		// A service's line for the hero under the title, nearer still (task items-001: "Sells food and drink.").
		Item.LineAlpha = 0.f;
		if (!Plate.ServiceLine.IsEmpty())
		{
			const float Reach = Settings->ServiceLineDistance;
			Item.LineAlpha = Plate.bIsTarget ? 1.f : 1.f - PlateClamp01((Plate.Distance - Reach * 0.8f) / FMath::Max(Reach * 0.2f, 1.f));
		}
		Item.bHasSub = Item.SubAlpha > 0.02f;
		Item.bHasLine = Item.LineAlpha > 0.02f;
		Item.bHasBar = Plate.Info.bShowHealth && Plate.Info.MaxHealth > 0.f && Plate.Info.Relation != EBSUnitRelation::Dead;
		Item.NameHeight = NameRow.GetSize().Y * Item.Scale;
		// The name rises as the line under it comes: no jump at the distance where it shows.
		Item.SubHeight = Item.bHasSub ? SubRow.GetSize().Y * Item.SubScale * Item.SubAlpha : 0.f;
		Item.LineHeight = Item.bHasLine ? SubRow.GetSize().Y * Item.SubScale * Item.LineAlpha : 0.f;
		Item.BarHeight = Item.bHasBar ? HealthRow.GetSize().Y + 4.f : 0.f;
		Item.GlyphSize = Plate.ServiceGlyph.IsNone() ? 0.f : FMath::RoundToFloat(SubRow.GetSize().Y * Item.SubScale * Settings->ServiceGlyphScale);

		const FBSUITypeStyle& Name = NameTypes.At(Item.Scale);
		const FBSUITypeStyle& Sub = SubTypes.At(Item.SubScale);
		if (Slot.UnitLevel != Plate.Info.Level)
		{
			Slot.UnitLevel = Plate.Info.Level;
			Slot.LevelText = Slot.UnitLevel > 0 ? FString::FromInt(Slot.UnitLevel) : FString();
		}
		Item.LevelWidth = Slot.LevelText.IsEmpty() ? 0.f : Paint.Measure(Slot.LevelText, Sub.Font) + 4.f;
		Item.NameWidth = Paint.Measure(Plate.Info.Name, Name.Font);
		Item.Width = Item.LevelWidth + Item.NameWidth;
		if (Item.bHasSub)
		{
			if (Plate.Info.bSubLineIsGuild && Slot.Guild != Plate.Info.SubLine)
			{
				Slot.Guild = Plate.Info.SubLine;
				Slot.GuildLine = FString::Printf(TEXT("<%s>"), *FBSText::Tr(Slot.Guild));   // the guild's name in the player's language; the signs are no words
			}
			Item.Width = FMath::Max(Item.Width, Paint.Measure(Plate.Info.bSubLineIsGuild ? Slot.GuildLine : Plate.Info.SubLine, Sub.Font) + (Item.GlyphSize > 0.f ? Item.GlyphSize + 3.f : 0.f));
		}
		if (Item.bHasLine)
		{
			Item.Width = FMath::Max(Item.Width, Paint.Measure(Plate.ServiceLine, Sub.Font));
		}
		if (Item.bHasBar)
		{
			Item.Width = FMath::Max(Item.Width, HealthRow.GetSize().X);
		}
		// Over the head, or over the icon that stands there (it rises as the icon comes).
		const float Bottom = Icon ? FMath::Lerp(At.Y - Settings->NameplateLift, FMath::Min(At.Y - Settings->NameplateLift, Icon->Centre.Y - Icon->Size * 0.5f - Settings->WorldIconGap), FMath::SmoothStep(0.f, 1.f, Icon->Shown))
			: At.Y - Settings->NameplateLift;
		float Top = Bottom - Item.NameHeight - Item.SubHeight - Item.LineHeight - Item.BarHeight;
		Item.Top = Top;
		// Reserve the selected creature's row in the same bounds as the name. Quest signs keep priority.
		Item.StatusCount = Plate.bIsTarget && Item.bHasBar && Plate.Info.Marker.IsNone() && Top > 30.f
			? FMath::Min(Model.TargetStatuses.Num(), FMath::FloorToInt32(Item.Width / 23.f)) : 0;
		if (Item.StatusCount > 0) Top -= 26.f;
		// Text is vertically centred in its row even while the guild/role row shrinks during its fade.
		// Its glyphs, outline and shadow still have their full height.
		float InkBottom = Bottom;
		auto IncludeText = [&](float Centre, const FBSUITypeStyle& Type)
		{
			const float Half = 0.5f * Paint.GlyphHeight(Type.Font, Paint.GetScale());
			Top = FMath::Min(Top, Centre - Half);
			InkBottom = FMath::Max(InkBottom, Centre + Half + Type.ShadowOffset.Y);
		};
		IncludeText(Item.Top + Item.NameHeight * 0.5f, Name);
		if (!Slot.LevelText.IsEmpty())
		{
			IncludeText(Item.Top + Item.NameHeight * 0.5f + 1.f, Sub);
		}
		if (Item.bHasSub)
		{
			IncludeText(Item.Top + Item.NameHeight + Item.SubHeight * 0.5f, Sub);
		}
		if (Item.bHasLine)
		{
			IncludeText(Item.Top + Item.NameHeight + Item.SubHeight + Item.LineHeight * 0.5f, Sub);
		}
		Item.Natural =FBox2f(FVector2f(At.X - Item.Width * 0.5f - 2.f, Top), FVector2f(At.X + Item.Width * 0.5f + 2.f, InkBottom));
		if (!BoxesMeet(Item.Natural, Viewport, FVector2f::ZeroVector))
		{
			continue;
		}
		// A plate that the picture's side cuts showed only its last letters ("...glade" at the left edge; the judge's
		// second look, bag-001): it fades as it leaves, and is gone when half of its width is outside.
		const float InsideWidth = FMath::Min(Item.Natural.Max.X, Viewport.Max.X) - FMath::Max(Item.Natural.Min.X, Viewport.Min.X);
		Item.Alpha *= PlateClamp01((InsideWidth / FMath::Max(Item.Natural.GetSize().X, 1.f) - 0.5f) / 0.35f);
		if (Item.Alpha <= 0.01f)
		{
			continue;
		}

		// (Only the target's and the party's. Until icons-001 everyone with a quest's marker too, for the marker's sake: the
		// marker is an icon of its own now, and six names over six horses lay on each other.)
		Item.bAnchored = Plate.IsAnchored();
		Item.MarkerSize = Icon ? Icon->Size : 0.f;
		const AActor* Body = Plate.Actor.Get();
		Item.Depth = FVector::DotProduct((Body ? Body->GetActorLocation() : Plate.Info.WorldLocation) - Eye, Forward);
		for (int32 Box = 0; Box < BubbleBoxes.Num(); ++Box)
		{
			if (BubbleBoxes[Box].Speaker == Plate.Actor.Get())
			{
				Item.BubbleBox = Box;
				BubbleBoxes[Box].bHasPlate = true;
				break;
			}
		}
		PlateItems.Add(MoveTemp(Item));
	}
	PlateItems.Sort([](const FPlateItem& A, const FPlateItem& B)
	{
		if (A.bAnchored != B.bAnchored)
		{
			return A.bAnchored;
		}
		// Who has an icon is read before who has none.
		if ((A.MarkerSize > 0.f) != (B.MarkerSize > 0.f))
		{
			return A.MarkerSize > 0.f;
		}
		return A.Depth != B.Depth ? A.Depth < B.Depth : A.Key < B.Key;
	});

	// A bubble of somebody with no plate in the picture (the player's own) stands where it always did.
	for (FBubbleBox& Bubble : BubbleBoxes)
	{
		if (!Bubble.bHasPlate)
		{
			PlaceBubble(Bubble, nullptr);
		}
	}

	// Character plates stay put. Until then a plate that met a stronger one was moved up by its own height, up to
	// three times, and was put away when there was still no room: in the knights' yard Haathek's plate stood two
	// heights over his head because Zorna stood before him. Now every plate stays where its own body's head puts it.
	// Where two meet, the nearer one is drawn on top; the farther one fades by as much of it as lies under the plates
	// that show before it, and is put away when nearly all of it does (a name drawn on a name reads as neither).
	// The pinned plates (the target's, the party's) are never faded: the others give way to them. No name takes an icon
	// away: they are drawn over the names, each over its own head (icons-001).
	const float FadeFrom = FMath::Clamp(Settings->NameplateFadeFromShare, 0.f, 0.9f);
	const float HideFrom = FMath::Clamp(Settings->NameplateHideFromShare, FadeFrom + 0.05f, 0.95f);
	const float GoneAt = FMath::Min(1.f, HideFrom + 0.2f);
	const float UnderAlpha = FMath::Clamp(Settings->NameplateUnderAlpha, 0.05f, 1.f);
	const FBox2f HeroBox = PlateItems.IsEmpty() ? FBox2f(ForceInit) : HeroScreenBounds(*Controller, Project, PixelsToLocal, Eye, Forward);
	auto OverHero = [&HeroBox](const FBox2f& Box) { return HeroBox.Max.X > HeroBox.Min.X && BoxesMeet(Box, HeroBox, FVector2f::ZeroVector); };
	ShownBoxes.Reset();
	// The icons are drawn over the names: a name fades by as much of it as lies under one (its own is never on it).
	if (Icons)
	{
		TArray<TPair<uint32, const FBSUIWorldIcon*>> Order;
		Icons->InOrder(Order);
		for (const TPair<uint32, const FBSUIWorldIcon*>& Each : Order)
		{
			if (Each.Value->Shown > 0.5f)
			{
				ShownBoxes.Add(Each.Value->Box());
			}
		}
	}
	// Every plate drawn so far, faint ones too, and whose it is: for two plates of one name, below.
	TArray<TPair<FBox2f, int32>, TInlineAllocator<16>> DrawnPlates;
	for (FPlateItem& Item : PlateItems)
	{
		Item.Box = Item.Natural;
		Item.bRoom = true;
		Item.Under = 0.f;
		Item.Cover = 1.f;
		if (!Item.bAnchored)
		{
			// Names keep off the player's hero, all but his own (shown when he chooses to see it): until bag-001 his
			// own name lay on his own box and was never drawn, standing or fallen.
			const bool bOwn = Model.Plates[Item.Plate].Actor.Get() == Controller->GetPawn();
			// (Who has a quest's icon keeps the name there too, as before icons-001. A trader's or a trainer's goes; the
			// icon under it stays, since nothing hides an icon.)
			const bool bQuestIcon = Item.MarkerSize > 0.f && !Model.Plates[Item.Plate].bServiceSign;
			Item.bOverHero = !bOwn && !bQuestIcon && OverHero(Item.Natural);
			const FVector2f Size = Item.Natural.GetSize();
			Item.Under = FMath::Min(1.f, AreaUnder(Item.Natural, ShownBoxes) / FMath::Max(Size.X * Size.Y, 1.f));
			Item.Cover = Item.Under <= FadeFrom ? 1.f
				: Item.Under < HideFrom ? FMath::Lerp(1.f, UnderAlpha, (Item.Under - FadeFrom) / (HideFrom - FadeFrom))
				: Item.Under < GoneAt ? FMath::Lerp(UnderAlpha, 0.f, (Item.Under - HideFrom) / FMath::Max(GoneAt - HideFrom, 0.01f))
				: 0.f;
			// Two plates of one name and kind that meet (the Road Wardens posted at the Riftway Gate, polish-001): the
			// farther one tells nothing the nearer does not, and a "Road Warden" over a "Road Warden" reads as neither.
			// It is put away as soon as the two touch, not only once most of it lies under the other; it still never
			// moves. Different names keep the fade above. The nearer one counts while it is drawn at all, faint under a
			// third plate too (the judge's read), and one put away comes back only once a few pixels lie between the two,
			// so that two wardens walking past each other do not make it blink at the touch.
			const FBSNameplateInfo& Mine = Model.Plates[Item.Plate].Info;
			const FPlateSlot* Before = Slots.Find(Item.Key);
			const FVector2f SameNameGap = Before && !Item.bNew && Before->Room < 0.5f ? FVector2f(6.f, 3.f) : FVector2f::ZeroVector;
			for (int32 Other = 0; Other < DrawnPlates.Num() && Item.Cover > 0.f; ++Other)
			{
				const FBSNameplateInfo& Theirs = Model.Plates[DrawnPlates[Other].Value].Info;
				if (Theirs.Relation == Mine.Relation && Theirs.Name.Equals(Mine.Name) && BoxesMeet(Item.Natural, DrawnPlates[Other].Key, SameNameGap))
				{
					Item.Cover = 0.f;
				}
			}
			Item.bRoom = !Item.bOverHero && Item.Cover > 0.f;
		}
		if (Item.bRoom)
		{
			DrawnPlates.Emplace(Item.Natural, Item.Plate);
		}
		// Only a plate that reads takes room from those behind it: one that is nearly gone hides nobody.
		if (Item.bRoom && Item.Cover >= UnderAlpha)
		{
			ShownBoxes.Add(Item.Natural);
		}
		if (Item.BubbleBox != INDEX_NONE)
		{
			// The speaker's own icon, where it stands under his name: the bubble goes over both.
			FBubbleBox& Own = BubbleBoxes[Item.BubbleBox];
			Own.bOwnMarker = Item.MarkerSize > 0.f;
			FBox2f Over = Item.Box;
			if (Own.bOwnMarker)
			{
				Own.OwnMarker = Icons->Find(Item.Key)->Box();
				Over = Item.bRoom ? Over + Own.OwnMarker : Own.OwnMarker;
			}
			PlaceBubble(Own, Item.bRoom || Own.bOwnMarker ? &Over : nullptr);
		}
	}

	SettleBubbles();

	// All bubbles now have their final positions: what shows of each plate, and the counts for the checks.
	int32 Lifted = 0, NoRoom = 0, Covered = 0, Drawn = 0, Pairs = 0, Faded = 0;
	const FVector2f CoverGap(4.f, 2.f);
	for (FPlateItem& Item : PlateItems)
	{
		FPlateSlot& Slot = *Slots.Find(Item.Key);
		const FBSUIPlate& Plate = Model.Plates[Item.Plate];
		int32 Why = 0;
		if (!Item.bAnchored)
		{
			for (const FCover& Cover : Covers)
			{
				if (Cover.Speaker != Plate.Actor.Get() && BoxesMeet(Item.Box, Cover.Box, CoverGap))
				{
					Why = Cover.Kind;
					break;
				}
			}
			if (Why == 0 && !Item.bRoom)
			{
				Why = Item.bOverHero ? 6 : 3;
			}
		}
		else
		{
			// A pinned plate keeps its place under a bubble or the title, but not under an open window: its marker
			// would show through the window's plate.
			for (const FCover& Cover : Covers)
			{
				if (Cover.Kind == 7 && BoxesMeet(Item.Box, Cover.Box, CoverGap))
				{
					Why = 7;
					break;
				}
			}
		}
		if (Why != 0)
		{
			Slot.Room = (Item.bRoom || Why == 3) && !Item.bNew ? FMath::Max(0.f, Slot.Room - FadeStep) : 0.f;
			Slot.bWaiting = Slot.Room * Item.Alpha <= 0.01f;
			if (Slot.bWaiting)
			{
				Slot.Room = 0.f;
			}
			Slot.ClearSince = -1.0;
		}
		else if (Item.bAnchored)
		{
			Slot.bWaiting = false;
			Slot.Room = 1.f;
		}
		else
		{
			if (Slot.bWaiting)
			{
				if (Slot.ClearSince < 0.0 || Slot.DrawnAt != PreviousPaint)
				{
					Slot.ClearSince = Model.Now;
				}
				Slot.bWaiting = Model.Now - Slot.ClearSince < Settings->NameplateReturnSeconds;
			}
			if (!Slot.bWaiting)
			{
				// As much as the plates before it leave of it, come to in the fade's own time: no flicker where two
				// names slide over each other.
				Slot.Room = Item.bNew ? Item.Cover : Slot.Room < Item.Cover ? FMath::Min(Item.Cover, Slot.Room + FadeStep) : FMath::Max(Item.Cover, Slot.Room - FadeStep);
			}
		}
		Slot.Why = Why;
		Slot.UnderSince = Item.bAnchored || Item.Under < GoneAt ? -1.0 : Slot.UnderSince < 0.0 ? Model.Now : Slot.UnderSince;
		Item.Alpha *= Slot.Room;
		Item.bDrawn = Item.Alpha > 0.01f;
		Slot.Alpha = Item.bDrawn ? Item.Alpha : 0.f;
		Slot.Natural = Item.Natural;
		Slot.Box = Item.Box;
		Slot.DrawnAt = Model.Now;
		if (Item.bDrawn)
		{
			++Drawn;
			// The counts for the checks: a plate off its own place (there must be none); a plate that stays drawn almost
			// whole although nearly all of it lies under others (a name on a name: counted once the fade has had its own
			// time and half as much again, so the frames in which a plate that was just covered goes are not a fault); a
			// plate that shows faded behind another.
			Lifted += FMath::Abs(Item.Natural.Max.Y - Item.Box.Max.Y) > 0.5f || FMath::Abs(Item.Natural.Min.X - Item.Box.Min.X) > 0.5f ? 1 : 0;
			Pairs += !Item.bAnchored && Item.Under >= GoneAt && Slot.Room > 0.6f && Slot.UnderSince >= 0.0
				&& Model.Now - Slot.UnderSince > Settings->NameplateFadeSeconds * 1.5f ? 1 : 0;
			Faded += !Item.bAnchored && Slot.Room < 0.95f ? 1 : 0;
		}
		NoRoom += Why == 3 ? 1 : 0;
		Covered += Why != 0 && Why != 3 ? 1 : 0;
	}
	PlatesDrawn = Drawn;
	Check.Now.Drawn = Drawn;
	Check.Now.Lifted = Lifted;
	Check.Now.NoRoom = NoRoom;
	Check.Now.Covered = Covered;
	Check.Now.Pairs = Pairs;
	if (bNewFrame)
	{
		++Check.Frames;
		Check.FewestDrawn = FMath::Min(Check.FewestDrawn, Drawn);
		Check.Pairs += Pairs;
		Check.FramesWithPairs += Pairs > 0 ? 1 : 0;
		Check.DrawnSum += Drawn;
		Check.Most.Drawn = FMath::Max(Check.Most.Drawn, Drawn);
		Check.Most.Lifted = FMath::Max(Check.Most.Lifted, Lifted);
		Check.Most.NoRoom = FMath::Max(Check.Most.NoRoom, NoRoom);
		Check.Most.Covered = FMath::Max(Check.Most.Covered, Covered);
		Check.Most.Pairs = FMath::Max(Check.Most.Pairs, Pairs);
		Check.FadedSamples += Faded;
		// What nobody has asked about for a second is forgotten.
		for (auto It = Slots.CreateIterator(); It; ++It)
		{
			if (It.Value().Seen < Model.Now - 1.0)
			{
				It.RemoveCurrent();
			}
		}
	}
}

bool SBSWorldLayer::AvoidFrames(FBubbleBox& Made, const FVector2f& Screen, const FVector2f& Tail) const
{
	// The rule (22 Nov 2026): a bubble is never drawn on a frame, a toast, a bar or a window, and none of them on it.
	// The frames keep their places; the bubble moves by the shortest way to a free place: sideways first (its tail
	// stays under its speaker as far as the bubble reaches), down under the part or up over it only when sideways is
	// much farther (a bubble moved down stands on its speaker, one moved up has the part between them). It keeps the
	// side it took while that side is still near the shortest (no hopping between two sides as the camera turns).
	// With no free place within three moves it is not drawn on that frame.
	const UBSUISettings* Settings = UBSUISettings::Get();
	const FVector2f Gap(Settings->BubbleFrameGap, Settings->BubbleFrameGap);
	const float Edge = 8.f;
	auto Meets = [this, &Gap, &Tail](const FBox2f& Box, bool bTail) -> int32
	{
		const FBox2f Whole(Box.Min, FVector2f(Box.Max.X, Box.Max.Y + (bTail ? Tail.Y : 0.f)));
		for (int32 Index = 0; Index < KeepOut.Num(); ++Index)
		{
			if (BoxesMeet(Whole, KeepOut[Index].Value, Gap))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	};
	const FBox2f Home = Made.Box;
	const int32 Met = KeepOut.Num() > 0 ? Meets(Home, true) : INDEX_NONE;
	if (Met == INDEX_NONE)
	{
		Made.Side = 0;
		Made.SidePart = NAME_None;
		return true;
	}
	struct FTry
	{
		FBox2f Box;
		int32 Side = 0;
		int32 Depth = 0;
	};
	TArray<FTry, TInlineAllocator<96>> Tries;
	Tries.Add(FTry{ Home, 0, 0 });
	const FVector2f Size = Home.GetSize();
	float BestCost = TNumericLimits<float>::Max();
	FTry Best;
	bool bFound = false;
	for (int32 Index = 0; Index < Tries.Num(); ++Index)
	{
		const FTry Try = Tries[Index];
		// A bubble that stands on or under its speaker's head has no tail: it would point at his chest.
		const bool bTail = Try.Box.Max.Y <= Made.At.Y - 4.f;
		const int32 On = Meets(Try.Box, bTail);
		if (On == INDEX_NONE)
		{
			if (Try.Box.Min.X < Edge - 0.5f || Try.Box.Max.X > Screen.X - Edge + 0.5f || Try.Box.Min.Y < Edge - 0.5f || Try.Box.Max.Y + Tail.Y > Screen.Y - Edge + 0.5f)
			{
				continue;
			}
			const FVector2f Move = Try.Box.Min - Home.Min;
			float Cost = FMath::Abs(Move.X) + FMath::Abs(Move.Y) * (Move.Y > 0.f ? Settings->BubbleDownCost : Settings->BubbleUpCost);
			Cost -= Try.Side == Made.Side ? Settings->BubbleSideHold : 0.f;
			// On its own speaker's quest marker only when there is no other free place at all.
			if (Made.bOwnMarker && BoxesMeet(Try.Box, Made.OwnMarker, FVector2f(2.f, 2.f)))
			{
				Cost += 4000.f;
			}
			if (Cost < BestCost)
			{
				BestCost = Cost;
				Best = Try;
				bFound = true;
			}
			continue;
		}
		if (Try.Depth >= 3 || Tries.Num() + 4 > 96)
		{
			continue;
		}
		const FBox2f& Part = KeepOut[On].Value;
		const FVector2f Moves[4] = {
			FVector2f(Part.Min.X - Gap.X - Size.X, Try.Box.Min.Y),
			FVector2f(Part.Max.X + Gap.X, Try.Box.Min.Y),
			FVector2f(Try.Box.Min.X, Part.Max.Y + Gap.Y),
			FVector2f(Try.Box.Min.X, Part.Min.Y - Gap.Y - Tail.Y - Size.Y) };
		for (int32 Side = 1; Side <= 4; ++Side)
		{
			Tries.Add(FTry{ FBox2f(Moves[Side - 1], Moves[Side - 1] + Size), Try.Depth == 0 ? Side : Try.Side, Try.Depth + 1 });
		}
	}
	if (!bFound)
	{
		Made.Side = 5;
		Made.SidePart = KeepOut[Met].Key;
		++BubblesNoRoom;
		return false;
	}
	Made.Box = Best.Box;
	Made.Bottom = Best.Box.Max.Y;
	Made.bTail = Made.Bottom <= Made.At.Y - 4.f;
	Made.TailX = FMath::Clamp(Made.At.X, Made.Box.Min.X + 12.f + Tail.X * 0.5f, FMath::Max(Made.Box.Min.X + 12.f + Tail.X * 0.5f, Made.Box.Max.X - 12.f - Tail.X * 0.5f));
	Made.Side = Best.Side;
	Made.SidePart = KeepOut[Met].Key;
	++BubblesMovedAside;
	return true;
}

void SBSWorldLayer::PaintPlates(FBSUIPaint& Paint, const FBSUIModel& Model) const
{
	FBSUIStyle& Style = Paint.Style;
	const FBSUIGroup& Group = Style.Group(TEXT("world.nameplate"));
	const FBox2f HealthRow = Group.Part(TEXT("health"));
	const FBSUITypeStyle NameType = PlateNameType(Style);
	const FBSUITypeStyle& SubType = Style.Type(TEXT("plate.sub"));

	FPlateTypes NameTypes(Style, NameType);
	FPlateTypes SubTypes(Style, SubType);

	// The weakest first: should two ever meet, the stronger lies on top.
	for (int32 Index = PlateItems.Num() - 1; Index >= 0; --Index)
	{
		const FPlateItem& Item = PlateItems[Index];
		if (!Item.bDrawn)
		{
			continue;
		}
		const FBSUIPlate& Plate = Model.Plates[Item.Plate];
		const float Alpha = Item.Alpha;
		const float Lift = Item.Natural.Max.Y - Item.Box.Max.Y;
		const float Top = Item.Top - Lift;
		const FVector2f At(Item.At.X, Item.At.Y - Lift);
		const FBSUITypeStyle& Name = NameTypes.At(Item.Scale);
		const FBSUITypeStyle& Sub = SubTypes.At(Item.SubScale);

		if (Item.StatusCount > 0)
		{
			const float Before = Paint.Alpha;
			Paint.Alpha *= Alpha;
			// The frame always has the whole list. On a short plate keep the harmful effects in view.
			const int32 Count = FMath::Min(Item.StatusCount, Model.TargetStatuses.Num());
			for (int32 Cell = 0; Cell < Count; ++Cell)
			{
				const FBSUIStatus& Effect = Model.TargetStatuses[Model.TargetStatuses.Num() - Count + Cell];
				const FVector2f Corner(At.X + (Cell - Count * 0.5f) * 23.f + 2.f, Top - 24.f);
				SBSBlessings::PaintIcon(Paint, Effect, FBox2f(Corner, Corner + FVector2f(19.f, 19.f)), false);
			}
			Paint.Alpha = Before;
		}

		// "12 Ilyra": the level, small and quiet, before the name in the colour of who it is.
		const FPlateSlot& Slot = Slots.FindChecked(Item.Key);
		const float Left = At.X - (Item.LevelWidth + Item.NameWidth) * 0.5f;
		if (!Slot.LevelText.IsEmpty())
		{
			Paint.Text(Slot.LevelText, Sub, FBox2f(FVector2f(Left, Top + 1.f), FVector2f(Left + Item.LevelWidth, Top + Item.NameHeight + 1.f)), Style.Color(TEXT("ivory.dim"), Alpha), EBSUIAlign::Left, false);
		}
		Paint.Text(Plate.Info.Name, Name, FBox2f(FVector2f(Left + Item.LevelWidth, Top), FVector2f(Left + Item.LevelWidth + Item.NameWidth + 4.f, Top + Item.NameHeight)),
			Style.Color(PlateRelationColor(Plate.Info.Relation), Alpha), EBSUIAlign::Left, false);

		if (Item.bHasSub && Item.GlyphSize > 0.f)
		{
			// A person with a quest's marker who also offers a service: the service's glyph, then the title, centred
			// together (task items-001: "the service shows in the name line").
			const FString& Words = Plate.Info.SubLine;
			const float WordsWidth = Words.IsEmpty() ? 0.f : Paint.Measure(Words, Sub.Font);
			const float Whole = Item.GlyphSize + (Words.IsEmpty() ? 0.f : 3.f + WordsWidth);
			const float RowCentre = Top + Item.NameHeight + Item.SubHeight * 0.5f;
			const FVector2f GlyphMin(At.X - Whole * 0.5f, RowCentre - Item.GlyphSize * 0.5f);
			Paint.Piece(Plate.ServiceGlyph, FBox2f(GlyphMin, GlyphMin + FVector2f(Item.GlyphSize, Item.GlyphSize)), FLinearColor(1.f, 1.f, 1.f, Alpha * Item.SubAlpha));
			if (!Words.IsEmpty())
			{
				const float WordsLeft = GlyphMin.X + Item.GlyphSize + 3.f;
				Paint.Text(Words, Sub, FBox2f(FVector2f(WordsLeft, Top + Item.NameHeight), FVector2f(WordsLeft + WordsWidth + 4.f, Top + Item.NameHeight + Item.SubHeight)),
					Style.Color(TEXT("ivory.dim"), Alpha * Item.SubAlpha), EBSUIAlign::Left, false);
			}
		}
		else if (Item.bHasSub)
		{
			Paint.Text(Plate.Info.bSubLineIsGuild ? Slot.GuildLine : Plate.Info.SubLine, Sub, FBox2f(FVector2f(At.X - 200.f, Top + Item.NameHeight), FVector2f(At.X + 200.f, Top + Item.NameHeight + Item.SubHeight)),
				Style.Color(Plate.Info.bSubLineIsGuild ? FName(TEXT("who.guild")) : FName(TEXT("ivory.dim")), Alpha * Item.SubAlpha), EBSUIAlign::Centre, false);
		}
		if (Item.bHasLine)
		{
			// The service's line for the hero, under the title: gold while his trainer has a lesson for him.
			const float LineTop = Top + Item.NameHeight + Item.SubHeight;
			Paint.Text(Plate.ServiceLine, Sub, FBox2f(FVector2f(At.X - 200.f, LineTop), FVector2f(At.X + 200.f, LineTop + Item.LineHeight)),
				Style.Color(Plate.bServiceBright ? FName(TEXT("thread.300")) : FName(TEXT("ivory.dim")), Alpha * Item.LineAlpha), EBSUIAlign::Centre, false);
		}
		if (Item.bHasBar)
		{
			const float BarWidth = HealthRow.GetSize().X;
			const float BarTop = Top + Item.NameHeight + Item.SubHeight + Item.LineHeight + 2.f;
			const FBox2f Bar(FVector2f(At.X - BarWidth * 0.5f, BarTop), FVector2f(At.X + BarWidth * 0.5f, BarTop + HealthRow.GetSize().Y));
			const float Before = Paint.Alpha;
			Paint.Alpha *= Alpha;
			Paint.Bar(TEXT("bar_track_10"), TEXT("bar_fill_6_tint"), Bar, Plate.Info.Health / Plate.Info.MaxHealth,
				Style.Color(Plate.Info.Relation == EBSUnitRelation::Hostile ? FName(TEXT("who.hostile")) : FName(TEXT("health"))));
			Paint.Alpha = Before;
		}

		// A plate that is nearly gone is not there for a click.
		if (Plate.Actor.IsValid() && Alpha > 0.3f)
		{
			FHit Hit;
			Hit.Rect = FBox2f(FVector2f(Item.Box.Min.X - 6.f, Top - 2.f), FVector2f(Item.Box.Max.X + 6.f, Item.Box.Max.Y + 2.f));
			Hit.Actor = Plate.Actor;
			Hits.Add(Hit);
		}
	}

	// The icons over the names, each over its own head; a click on one is a click on whom it belongs to.
	if (UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(Owner.Get()))
	{
		TArray<TPair<uint32, const FBSUIWorldIcon*>> Order;
		Icons->InOrder(Order);
		Icons->Paint(Paint, Model, *Owner->GetSettings(), Order);
		for (const TPair<uint32, const FBSUIWorldIcon*>& Each : Order)
		{
			if (Each.Value->Shown > 0.3f && Each.Value->Actor.IsValid())
			{
				FHit Hit;
				Hit.Rect = Each.Value->Box();
				Hit.Actor = Each.Value->Actor;
				Hits.Add(Hit);
			}
		}
	}
}

void SBSWorldLayer::PaintBubbles(FBSUIPaint& Paint, const FBSUIModel& Model) const
{
	FBSUIStyle& Style = Paint.Style;
	const FBSUITypeStyle& Body = Style.Type(TEXT("body"));
	const FVector2f Tail = Style.Piece(TEXT("bubble_tail")).Size;
	for (const FBubbleBox& Made : BubbleBoxes)
	{
		if (!Made.bPlaced)
		{
			continue;
		}
		const FBSUIBubble& Bubble = Model.Bubbles[Made.Bubble];
		// The count behind "never on a frame": the box as it is drawn, against every part's box as it stands (no gap).
		for (const TPair<FName, FBox2f>& Part : KeepOut)
		{
			if (BoxesMeet(Made.Box, Part.Value, FVector2f::ZeroVector))
			{
				++BubblesOnFrames;
				break;
			}
		}
		const float Before = Paint.Alpha;
		Paint.Alpha *= Made.Alpha;
		Paint.Piece(TEXT("plate_tooltip"), Made.Box);
		if (Made.bTail)
		{
			Paint.Piece(TEXT("bubble_tail"), FBox2f(FVector2f(Made.TailX - Tail.X * 0.5f, Made.Bottom - 1.f), FVector2f(Made.TailX + Tail.X * 0.5f, Made.Bottom - 1.f + Tail.Y)));
		}
		for (int32 Row = 0; Row < Made.Rows.Num(); ++Row)
		{
			const float Y = Made.Box.Min.Y + 7.f + Row * Body.LinePx;
			Paint.Text(Made.Rows[Row], Body, FBox2f(FVector2f(Made.Box.Min.X + 12.f, Y), FVector2f(Made.Box.Max.X - 12.f, Y + Body.LinePx)), Style.Color(Bubble.ColorToken), EBSUIAlign::Centre, false);
		}
		Paint.Alpha = Before;
	}
}

bool SBSWorldLayer::GetPlateShown(const AActor* Unit, float& OutAlpha, int32& OutWhy, FBox2f& OutBox, FBox2f* OutNatural) const
{
	const FPlateSlot* Slot = Unit ? Slots.Find(Unit->GetUniqueID()) : nullptr;
	if (!Slot || Slot->DrawnAt < LaidOutAt)
	{
		return false;
	}
	OutAlpha = Slot->Alpha;
	OutWhy = Slot->Why;
	OutBox = Slot->Box;
	if (OutNatural)
	{
		*OutNatural = Slot->Natural;
	}
	return true;
}

void SBSWorldLayer::ResetPlateCheck() const
{
	const FBSUIPlateCheck::FCount Now = Check.Now;
	Check = FBSUIPlateCheck();
	bMeasurePlates = true;
	Check.Now = Now;
	Check.Since = LaidOutAt;
}
