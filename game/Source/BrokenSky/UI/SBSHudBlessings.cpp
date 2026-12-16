// Active effects on the player's frame and the selected unit. Timers belong to combat.
#include "SBSHud.h"
#include "GameFramework/Character.h"
#include "BSRuneSubsystem.h"
#include "BSText.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"

namespace
{
	FName StatusPicture(const FBSUIStatus& Effect, FBSUIStyle& Style)
	{
		if (!Effect.Icon.IsNone() && Style.IsDrawable(Effect.Icon)) return Effect.Icon;
		const FName Kind = Effect.Kind;
		if (Kind == TEXT("stun")) return TEXT("icon_skill_shield_bash");
		if (Kind == TEXT("root")) return TEXT("icon_skill_entangle");
		if (Kind == TEXT("slow")) return TEXT("icon_skill_frost_shard");
		if (Kind == TEXT("mark")) return TEXT("icon_skill_keen_eye");
		if (Kind == TEXT("absorb") || Kind == TEXT("immune")) return TEXT("icon_skill_ward");
		if (Kind == TEXT("guard")) return TEXT("icon_skill_guard");
		if (Kind == TEXT("empower")) return TEXT("icon_skill_war_cry");
		if (Kind == TEXT("damage") || Kind == TEXT("burn")) return TEXT("icon_skill_fire_bolt");
		return Effect.bHarmful ? FName(TEXT("icon_skill_attack")) : FName(TEXT("icon_skill_renewal"));
	}

	FBox2f StatusRect(const FBSUIGroup& Group, const TArray<FBSUIStatus>& Effects, int32 Index)
	{
		const int32 PerRow = FMath::Max(1, Group.RepeatCount);
		const int32 Column = Index % PerRow;
		const int32 Row = Index / PerRow;
		const bool bGap = Effects[Index].bHarmful && !Effects[Row * PerRow].bHarmful;
		const FVector2f Shift(4.f + Group.RepeatPitch.X * Column + (bGap ? 10.f : 0.f), 50.f * Row);
		const FBox2f Icon = Group.Part(TEXT("icon"));
		return FBox2f(Icon.Min + Shift, Icon.Max + Shift);
	}

	FBox2f StatusHit(const FBSUIGroup& Group, const FBox2f& Icon, const FBSUIStatus& Effect)
	{
		if (Effect.SecondsLeft <= 0.f) return Icon;
		const FBox2f Time = Group.Part(TEXT("time"));
		return FBox2f(FVector2f::Min(Icon.Min, Icon.Min + Time.Min), FVector2f::Max(Icon.Max, Icon.Min + Time.Max));
	}
}

const TArray<FBSUIStatus>& SBSBlessings::Effects(const FBSUIModel& Model) const
{
	return GetPartName() == TEXT("blessings") ? Model.HeroStatuses : Model.TargetStatuses;
}

float SBSBlessings::PartyShift(FBSUIStyle& Style, const FBSUIModel& Model)
{
	if (Model.HeroStatuses.IsEmpty()) return 0.f;
	const FBSUIGroup& Row = Style.Group(TEXT("hud.buffs"));
	const FBSUIGroup& Party = Style.Group(TEXT("hud.party"));
	const FBox2f Last = StatusRect(Row, Model.HeroStatuses, Model.HeroStatuses.Num() - 1);
	return FMath::Max(Row.Offset.Y + Last.Max.Y + 22.f - Party.Offset.Y, 0.f);
}

bool SBSBlessings::WantsPaint(const FBSUIModel& Model) const
{
	const bool bHero = GetPartName() == TEXT("blessings");
	return !Model.bTitle && (bHero ? Model.Player.bValid : Model.Target.bValid) && !Effects(Model).IsEmpty();
}

void SBSBlessings::Footprint(const FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, TArray<FBox2f>& Out) const
{
	if (!WantsPaint(Model)) return;
	const TArray<FBSUIStatus>& Rows = Effects(Model);
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FBox2f Rect = StatusRect(Group, Rows, Index);
		Out.Add(StatusHit(Group, Rect, Rows[Index]));
	}
}

bool SBSBlessings::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem || !WantsPaint(Subsystem->GetModel())) return false;
	const TArray<FBSUIStatus>& Rows = Effects(Subsystem->GetModel());
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FBox2f Rect = StatusRect(Group, Rows, Index);
		if (StatusHit(Group, Rect, Rows[Index]).IsInside(Local)) return true;
	}
	return false;
}

void SBSBlessings::PaintIcon(FBSUIPaint& Paint, const FBSUIStatus& One, const FBox2f& Rect, bool bHover)
{
	FBSUIStyle& Style = Paint.Style;
	const bool bTimed = One.SecondsLeft > 0.f;
	const FLinearColor Edge = One.bHarmful ? Style.Color(TEXT("danger")) : One.Colour;
	Paint.Fill(Rect.ExpandBy(2.f), Style.Color(TEXT("cloak.950")));
	Paint.Fill(Rect.ExpandBy(1.f), bHover ? Style.Color(TEXT("ivory")) : Edge);
	Paint.Fill(Rect, Style.Color(TEXT("cloak.950")));
	const FName Picture = StatusPicture(One, Style);
	Paint.Piece(Picture, Rect.ExpandBy(-1.f));
	if (bTimed && One.SecondsTotal > 0.f)
	{
		Paint.Wedge(Rect, FMath::Clamp(1.f - One.SecondsLeft / One.SecondsTotal, 0.f, 1.f), FLinearColor(0.01f, 0.016f, 0.03f, 0.56f));
	}
	Paint.Piece(TEXT("slot_line"), Rect);
	if (One.bHarmful)
	{
		// The notch also distinguishes harmful statuses without relying on colour.
		const FVector2f Low(Rect.GetCenter().X, Rect.Max.Y - 2.f);
		Paint.Line(Low - FVector2f(5.f, 4.f), Low, 2.5f, Edge);
		Paint.Line(Low, Low + FVector2f(5.f, -4.f), 2.5f, Edge);
	}
}

void SBSBlessings::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	FBSUIStyle& Style = Paint.Style;
	const FBSUITypeStyle Tiny = Style.Outlined(Style.Type(TEXT("tiny")));
	const TArray<FBSUIStatus>& Rows = Effects(Model);
	const bool bHero = GetPartName() == TEXT("blessings");
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FBSUIStatus& One = Rows[Index];
		const FBox2f Rect = StatusRect(Group, Rows, Index);
		const bool bTimed = One.SecondsLeft > 0.f;
		const FBox2f Hit = StatusHit(Group, Rect, One);
		const bool bHover = Hit.IsInside(Pointer);
		PaintIcon(Paint, One, Rect, bHover);
		if (bTimed)
		{
			const FBox2f Time(Group.Part(TEXT("time")));
			const FBox2f TimeRect(Rect.Min + Time.Min, Rect.Min + Time.Max);
			Paint.Text(UBSRuneSubsystem::ShortTimeText(One.SecondsLeft), Tiny, TimeRect,
				Style.Color(One.SecondsLeft <= 3.f ? TEXT("rune.amber") : TEXT("ivory")), EBSUIAlign::Centre, false);
		}
		if (!bHover || !Owner.IsValid()) continue;

		FBSUITooltip Tip;
		if (!(One.bBlessing && (bHero || Owner->GetTarget() == Owner->GetHero()) && Owner->BuildBlessingTooltip(One.Kind, Tip)))
		{
			Tip.Key = FName(*FString::Printf(TEXT("%s.%s.%s"), *GetPartName().ToString(), *One.Kind.ToString(), *One.SkillId.ToString()));
			Tip.Title = One.Name;
			Tip.TitleColor = One.bHarmful ? TEXT("danger") : TEXT("thread.300");
			Tip.Add(One.Does, TEXT("ivory"));
			if (bTimed)
			{
				Tip.Section();
				Tip.AddPair(BSLOC("Time left"), UBSRuneSubsystem::TimeText(One.SecondsLeft), TEXT("ivory.dim"), TEXT("ivory"));
			}
		}
		Tip.Side = 1;
		Tip.Anchor = Paint.ToAbsolute(Hit);
		Owner->OfferTooltip(Tip);
	}
}
