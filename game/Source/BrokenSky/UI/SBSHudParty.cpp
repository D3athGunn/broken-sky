// The party's frames under the player's own: one for each member (four at most, five online), with his portrait and level,
// his name, his class and his health. A click makes him the target. The sheet draws one frame (hud.party) and
// says four stand under each other; this widget's group is all of them (hud.party4, online hud.party5, made in BSUIStyle).

#include "SBSHud.h"
#include "BSUIGroupPanel.h"
#include "BSText.h"
#include "BSUINews.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"

namespace
{
	FBox2f PartyShifted(const FBox2f& Box, const FVector2f& Shift)
	{
		return FBox2f(Box.Min + Shift, Box.Max + Shift);
	}

	bool PartyInBox(const FBox2f& Box, const FVector2f& Point)
	{
		return Point.X >= Box.Min.X && Point.X <= Box.Max.X && Point.Y >= Box.Min.Y && Point.Y <= Box.Max.Y;
	}

	/** Where a member's frame stands from the first one's place: the frames' pitch, and lower by the blessings' row
	 *  while it shows (runes-001). */
	FVector2f PartyShift(FBSUIStyle& Style, const FBSUIModel& Model, const FBSUIGroup& Group, int32 Index)
	{
		return Group.RepeatPitch * static_cast<float>(Index) + FVector2f(0.f, SBSBlessings::PartyShift(Style, Model));
	}

	/** The plate of the frame of a member, in the widget's design pixels. */
	FBox2f PartyPlate(FBSUIStyle& Style, const FBSUIModel& Model, const FBSUIGroup& Group, int32 Index)
	{
		const FBSUIGroup& One = Style.Group(TEXT("hud.party"));
		const FBox2f Ring = One.Part(TEXT("ring"));
		const FBox2f Plate = One.Part(TEXT("plate"));
		const FVector2f Shift = PartyShift(Style, Model, Group, Index);
		return FBox2f(FVector2f(Ring.Min.X, FMath::Min(Ring.Min.Y, Plate.Min.Y)) + Shift, Plate.Max + Shift);
	}

	int32 PartyFramesDrawn(const FBSUIModel& Model, const FBSUIGroup& Group)
	{
		return FMath::Min(Model.Party.Num(), FMath::Max(Group.RepeatCount, 1));
	}
}

bool SBSPartyFrames::WantsPaint(const FBSUIModel& Model) const
{
	return Model.Party.Num() > 0;
}

bool SBSPartyFrames::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem)
	{
		return false;
	}
	return BSUIPartyFrameAt(*const_cast<UBSUISubsystem*>(Subsystem), Group, Local) != INDEX_NONE;
}

int32 BSUIPartyFrameAt(UBSUISubsystem& Interface, const FBSUIGroup& Group, const FVector2f& Local)
{
	const int32 Count = PartyFramesDrawn(Interface.GetModel(), Group);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (PartyInBox(PartyPlate(Interface.GetStyle(), Interface.GetModel(), Group, Index), Local))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void SBSPartyFrames::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem)
	{
		return;
	}
	const int32 Index = BSUIPartyFrameAt(*Subsystem, Group, Local);
	if (Index != INDEX_NONE)
	{
		Subsystem->TargetPartyMember(Index);
	}
}

void SBSPartyFrames::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem)
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const FBSUIGroup& One = Style.Group(TEXT("hud.party"));
	const AActor* Target = Subsystem->GetTarget();
	const float Whole = Paint.Alpha;
	const int32 Count = PartyFramesDrawn(Model, Group);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FBSUIPartyMember& Member = Model.Party[Index];
		const FBSUIUnitState& Unit = Member.Unit;
		const FVector2f Shift = PartyShift(Style, Model, Group, Index);
		const FBox2f Plate = PartyShifted(One.Part(TEXT("plate")), Shift);
		const bool bHover = PartyInBox(PartyPlate(Style, Model, Group, Index), Pointer);
		const bool bNear = Member.Body.IsValid();
		const bool bTargeted = bNear && Member.Body.Get() == Target;
		// A member too far to have a body is drawn paler: he is in the group, and cannot be made the target.
		Paint.Alpha = Whole * (bNear ? 1.f : 0.6f);
		Paint.Piece(TEXT("plate_hud"), Plate);
		if (bTargeted || bHover)
		{
			Paint.Piece(TEXT("plate_row_hover"), Plate.ExpandBy(-2.f), FLinearColor(1.f, 1.f, 1.f, bTargeted ? 1.f : 0.6f));
		}

		// The portrait through a disc with its ring, and the level on a small disc at its lower right.
		const FBox2f Portrait = PartyShifted(One.Part(TEXT("portrait")), Shift);
		const FVector2f PortraitCentre = Portrait.GetCenter();
		const float PortraitRadius = Portrait.GetSize().X * 0.5f;
		Paint.DiscFill(PortraitCentre, PortraitRadius, Style.Color(TEXT("cloak.900")));
		// Never an empty ring (BSUIShownPortrait): a member whose race the kit has no portrait of shows the fallback.
		Paint.DiscPiece(BSUIShownPortrait(Paint.Style, Unit.Portrait), PortraitCentre, PortraitRadius, Unit.bDead ? FLinearColor(0.45f, 0.45f, 0.5f, 1.f) : FLinearColor::White);
		const FBox2f Ring = PartyShifted(One.Part(TEXT("ring")), Shift);
		Paint.Piece(TEXT("ring_portrait_40"), Ring);
		if (Unit.Level > 0)
		{
			const FVector2f LevelCentre(Ring.Max.X - 5.f, Ring.Max.Y - 5.f);
			Paint.DiscFill(LevelCentre, 9.f, Style.Color(TEXT("thread.400")));
			Paint.DiscFill(LevelCentre, 7.8f, Style.Color(TEXT("cloak.900")));
			Paint.Text(FString::FromInt(Unit.Level), Style.Type(TEXT("tiny")), FBox2f(LevelCentre - FVector2f(9.f, 8.f), LevelCentre + FVector2f(9.f, 8.f)), Style.Color(TEXT("ivory")), EBSUIAlign::Centre, false);
		}

		// The name, and the class at the row's right end.
		FBox2f NameRect = PartyShifted(One.Part(TEXT("name")), Shift);
		NameRect.Min.X += 6.f;
		NameRect.Max.X = Plate.Max.X - 10.f;
		if (!Unit.ClassName.IsEmpty())
		{
			const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
			const float ClassWidth = Paint.Measure(Unit.ClassName, Small.Font);
			Paint.Text(Unit.ClassName, Small, NameRect, Style.Color(TEXT("ivory.dim")), EBSUIAlign::Right, false);
			NameRect.Max.X -= ClassWidth + 8.f;
		}
		Paint.Text(Unit.Name, Style.Type(TEXT("small.bold")), NameRect, Style.Color(Unit.bDead ? TEXT("who.dead") : TEXT("who.party")));

		FBox2f Health = PartyShifted(One.Part(TEXT("health")), Shift);
		Health.Min.X += 6.f;
		const float Share = Unit.MaxHealth > 0.f ? FMath::Clamp(Unit.Health / Unit.MaxHealth, 0.f, 1.f) : 0.f;
		Paint.Bar(TEXT("bar_track_10"), TEXT("bar_fill_6_tint"), Health, Share, Style.Color(TEXT("health")));

		if (Member.bLeader)
		{
			Paint.Piece(TEXT("orn_laurel"), FBox2f(FVector2f(Plate.Max.X - 22.f, Plate.Min.Y - 9.f), FVector2f(Plate.Max.X - 4.f, Plate.Min.Y + 9.f)));
		}

		if (bHover)
		{
			FBSUITooltip Tip;
			Tip.Key = FName(*(TEXT("party_") + Unit.Name));
			Tip.Title = Unit.Name;
			Tip.TitleColor = TEXT("who.party");
			Tip.Add(BSFMT("Level {Level} {Class}", { TEXT("Level"), Unit.Level }, { TEXT("Class"), Unit.ClassName }), TEXT("ivory"));
			Tip.Add(bNear ? FString(BSLOC("In your group. Click to make them your target.")) : FString(BSLOC("In your group, too far away to see.")));
			Subsystem->OfferTooltip(Tip);
		}
	}
	Paint.Alpha = Whole;
}
