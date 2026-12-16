// The test commands of the icons over the world and on the two maps (task icons-001): BSUIIconWatch writes every icon's
// place frame by frame, BSUIGoalCheck says whether the minimap shows where each open quest wants the hero to go.
// Members of UBSUICheats, declared in BSUICheats.h.

#include "BSUICheats.h"
#include "BSQuestSubsystem.h"
#include "BSQuestTypes.h"
#include "BSUIIcons.h"
#include "BSUIMapSigns.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"

void UBSUICheats::BSUIIconWatch(float Seconds, const FString& Name)
{
	if (UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(this))
	{
		Icons->StartWatch(Seconds, Name);
	}
}

void UBSUICheats::BSUIGoalCheck(int32 Report)
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Subsystem || !Quests)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIGoalCheck: no interface or no quests"));
		return;
	}
	const FBSUIModel& Model = Subsystem->GetModel();
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	// What the minimap draws now, by the painter's own list.
	TArray<FBSUIMinimapSign> Signs;
	FBSUIMapSigns::LayMinimap(*Subsystem, Signs);
	const UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(this);
	const float Radius = Subsystem->GetStyle().Group(TEXT("hud.minimap")).Part(TEXT("map")).GetSize().X * 0.5f;
	const float CmPerPixel = FMath::Max(Model.MinimapCmPerPixel, 1.f);
	const FVector2f Hero = Subsystem->GetMapHero();
	// Why a sign is not where its place is, or not in its quest's colour; nothing when all is well.
	auto Fault = [&](const FBSUIMinimapSign& Sign, const FBSUIMapMark& Mark, FName Quest) -> FString
	{
		const FVector2f True = ((Sign.bGuide ? Model.Guide.Goal : Mark.World) - Hero) / CmPerPixel;
		const float Aside = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2f::DotProduct(Sign.At.GetSafeNormal(), True.GetSafeNormal()), -1.f, 1.f)));
		if (!Sign.bRim && FVector2f::Distance(Sign.At, True) > 1.5f)
		{
			return FString::Printf(TEXT("%.1f px from where the place is"), FVector2f::Distance(Sign.At, True));
		}
		if (Sign.bRim && (FMath::Abs(Sign.At.Size() - FBSUIMapSigns::RimReach(Radius, Sign.At.GetSafeNormal())) > 1.f || True.Size() < FBSUIMapSigns::RimReach(Radius, True.GetSafeNormal()) - 1.f))
		{
			return TEXT("not on the rim, or on it for a place inside");
		}
		if (Sign.bRim && (Aside > (Sign.bGuide ? 0.5f : FBSUIMapSigns::RimAside + 0.5f) || FVector2f::DotProduct(Sign.Way, True.GetSafeNormal()) < 0.9999f))
		{
			return FString::Printf(TEXT("%.1f degrees from the place's direction"), Aside);
		}
		if (Icons && !Mark.Colours.ContainsByPredicate([Colour = Icons->QuestColour(Quest)](const FLinearColor& Each) { return Each.Equals(Colour, 0.002f); }))
		{
			return TEXT("not in its quest's colour");
		}
		return FString();
	};
	int32 Wanted = 0, Missing = 0;
	auto Check = [&](const FBSQuestLogEntry& Entry, FName What, const FString& Text)
	{
		++Wanted;
		FString Is = TEXT("no mark carries it");
		bool bShown = false;
		for (int32 Index = 0; Index < Model.Marks.Num() && !bShown; ++Index)
		{
			const FBSUIMapMark& Mark = Model.Marks[Index];
			const bool bCarries = (Mark.QuestId == Entry.Id && Mark.NoteWhat == What)
				|| Mark.MoreNotes.ContainsByPredicate([&](const FBSUIMapNote& Note) { return Note.QuestId == Entry.Id && Note.What == What; });
			if (!bCarries)
			{
				continue;
			}
			const FBSUIMinimapSign* Sign = Signs.FindByPredicate([Index](const FBSUIMinimapSign& Row) { return Row.Mark == Index; });
			const FString Wrong = Sign ? Fault(*Sign, Mark, Entry.Id) : FString(TEXT("NOT DRAWN"));
			Is = FString::Printf(TEXT("'%s' %.0f m away, %s%s%s"), *Mark.Name, FVector2f::Distance(Mark.World, Hero) / 100.f,
				!Sign ? TEXT("") : Sign->bGuide ? TEXT("the chosen quest's, ") : TEXT(""), !Sign ? TEXT("") : Sign->bRim ? TEXT("on the rim ") : TEXT("in the disc "), *Wrong);
			bShown = Sign && Wrong.IsEmpty();
		}
		Missing += bShown ? 0 : 1;
		if (bShown || Report != 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSUIGoalCheck: %s %s %s '%s': %s"), bShown ? TEXT("yes") : TEXT("NO"), *Entry.Id.ToString(), *What.ToString(), *Text, *Is);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSUIGoalCheck: NO %s %s '%s': %s"), *Entry.Id.ToString(), *What.ToString(), *Text, *Is);
		}
	};
	for (const FBSQuestLogEntry& Entry : Entries)
	{
		if (Entry.State == EBSQuestState::ReadyToTurnIn)
		{
			// (The Treasure Hunt is handed in to nobody: its chest ends it.)
			if (!Entry.TurnInNpc.IsNone())
			{
				Check(Entry, TEXT("turnin"), Entry.TurnInName);
			}
			continue;
		}
		for (const FBSQuestObjectiveView& Objective : Entry.Objectives)
		{
			// (The steps to come that the list names too.)
			if (!Objective.bDone && (Objective.bCurrent || Objective.Step > Entry.CurrentStep))
			{
				Check(Entry, Objective.Id, Objective.Text);
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIGoalCheck: %d quests, %d places wanted, %d not shown on the minimap"), Entries.Num(), Wanted, Missing);
	if (Entries.IsEmpty() && Report == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIGoalCheck: NO, there is no quest in the log to look for"));
	}
}
