// Read only the quest log and the marks already discovered by this player.
// Road finding is local, including on a client without a simulated population.
#include "BSUIQuestGuide.h"
#include "BSAIPlayerData.h"
#include "BSAIPlayerSettings.h"
#include "BSAIPlayerSubsystem.h"
#include "BSRouteGraph.h"
#include "BSQuestTypes.h"
#include "BSNpcSettings.h"
#include "BSQuestSettings.h"
#include "BSUITypes.h"
#include "BSText.h"
#include "BrokenSky.h"

namespace
{
	FVector2f GuideXY(const FVector& Point)
	{
		return FVector2f(static_cast<float>(Point.X), static_cast<float>(Point.Y));
	}

	bool GuideSafeLeg(const FBSRouteGraph& Roads, const FVector2f& From, const FVector2f& To)
	{
		// The road graph opens gaps at crossings. These belong to the road alone.
		const FVector A(From.X, From.Y, 0.);
		const FVector B(To.X, To.Y, 0.);
		const FBox2D Bounds = FBox2D(FVector2D(A.ComponentMin(B)), FVector2D(A.ComponentMax(B))).ExpandBy(50.);
		for (const FBSRouteGraph::FCliffSegment& Rim : Roads.UncutCliffs.IsEmpty() ? Roads.Cliffs : Roads.UncutCliffs)
		{
			if (!Bounds.Intersect(FBox2D(FVector2D::Min(Rim.A, Rim.B), FVector2D::Max(Rim.A, Rim.B)))) continue;
			FVector Link;
			FVector Cliff;
			FMath::SegmentDistToSegmentSafe(A, B, FVector(Rim.A, 0.), FVector(Rim.B, 0.), Link, Cliff);
			if (FVector::DistSquared(Link, Cliff) < 2500.) return false;
		}
		return true;
	}

	bool GuideRoads(const FBSRouteGraph& Roads, const FVector2f& Hero, const FVector2f& Goal, TArray<FVector2f>& Out)
	{
		// The population's route finder also returns direct legs when it cannot join two roads.
		// Never draw those through a cliff. Only the authored graph can take us across the rift.
		auto Try = [&](const FVector& From, const FVector& To)
		{
			FBSRoutePath Route;
			if (!Roads.FindPath(From, To, Route, 150.f) || !Route.IsValid()) return false;
			bool bRoad = false;
			for (int32 I = 1; I < Route.Points.Num(); ++I)
			{
				const FBSPathPoint& A = Route.Points[I - 1];
				const FBSPathPoint& B = Route.Points[I];
				if (A.bRoad) bRoad = true;
				else if (!GuideSafeLeg(Roads, GuideXY(A.Pos), GuideXY(B.Pos))) return false;
			}
			if (!bRoad && FVector2f::Distance(Hero, Goal) > 9000.f) return false;
			Out.Reset();
			Out.Add(Hero);
			for (const FBSPathPoint& Point : Route.Points)
			{
				const FVector2f At = GuideXY(Point.Pos);
				if (FVector2f::DistSquared(Out.Last(), At) > 4.f) Out.Add(At);
			}
			if (FVector2f::DistSquared(Out.Last(), Goal) > 4.f) Out.Add(Goal);
			return Out.Num() > 1;
		};
		if (Try(FVector(Hero.X, Hero.Y, 0.), FVector(Goal.X, Goal.Y, 0.))) return true;
		// A road on the far side of a drop can be the nearest in plan. Pick the nearest
		// reachable road on this side instead, at both ends.
		using FApproaches = TArray<int32, TInlineAllocator<4>>;
		auto Approach = [&](const FVector2f& At)
		{
			TArray<TPair<float, int32>> Near;
			for (int32 Index = 0; Index < Roads.Nodes.Num(); ++Index)
			{
				const float D = FVector2f::DistSquared(At, GuideXY(Roads.Nodes[Index].Pos));
				if (D < FMath::Square(12500.f) && !Roads.Nodes[Index].Edges.IsEmpty()) Near.Emplace(D, Index);
			}
			Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
			FApproaches Options;
			for (const TPair<float, int32>& Candidate : Near)
			{
				if (GuideSafeLeg(Roads, At, GuideXY(Roads.Nodes[Candidate.Value].Pos))) Options.Add(Candidate.Value);
				if (Options.Num() == 4) break;
			}
			return Options;
		};
		const FApproaches Starts = Approach(Hero);
		const FApproaches Ends = Approach(Goal);
		for (int32 Start : Starts)
		{
			for (int32 End : Ends)
			{
				if (Start != End)
				{
					if (Try(Roads.Nodes[Start].Pos, Roads.Nodes[End].Pos)) return true;
				}
				else if (FVector2f::Distance(Hero, Goal) <= 9000.f)
				{
					Out = { Hero, GuideXY(Roads.Nodes[Start].Pos), Goal };
					return true;
				}
			}
		}
		return false;
	}
}

const FBSRouteGraph* FBSUIQuestGuide::Roads(const UObject* WorldContext)
{
	const UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(WorldContext);
	if (AI && AI->GetGraph().Nodes.Num() > 1 && !AI->GetGraph().Cliffs.IsEmpty()) return &AI->GetGraph();
	if (!bTriedRoads)
	{
		bTriedRoads = true;
		TSharedPtr<FBSRouteGraph> Local = MakeShared<FBSRouteGraph>();
		const UBSAIPlayerSettings* Settings = UBSAIPlayerSettings::Get();
		FRandomStream Random(0);
		FString Error;
		if (BSAIPlayerDataIO::BuildZoneGraph(*Local, BSAIPlayerDataIO::DataPath(Settings->ZonePlanFile),
			BSAIPlayerDataIO::DataPath(TEXT("zone_data.json")), BSAIPlayerDataIO::DataPath(Settings->PlacesFile), Random, Error)
			&& !Local->Cliffs.IsEmpty())
		{
			ClientRoads = MoveTemp(Local);
		}
		else UE_LOG(LogBrokenSky, Warning, TEXT("Quest route has no zone graph: %s"), *Error);
	}
	return ClientRoads.Get();
}

void FBSUIQuestGuide::Choose(FName Id, FName What, FName Mark)
{
	const bool bSame = Id == Quest && (What.IsNone() || Step == What) && (Mark.IsNone() || Key == Mark);
	bRoute = !bSame || !bRoute;
	if (!bSame)
	{
		Quest = Id;
		Step = What;
		Key = Mark;
	}
	Path.Reset();
	bSolved = false;
}

bool FBSUIQuestGuide::Matches(const FBSUIMapMark& Mark) const
{
	return bKnown && Mark.Key == Key && Mark.HasNote(Quest, Step);
}

FString FBSUIQuestGuide::Hint() const
{
	if (!bKnown) return BSLOC("Location unknown");
	if (!bRoute) return BSLOC("Show route");
	if (bArrived) return BSLOC("You are here");
	if (Path.IsEmpty()) return BSLOC("No safe route");
	return BSLOC("Hide route");
}

void FBSUIQuestGuide::Update(const UObject* WorldContext, const FVector2f& Hero, double HeroZ, const TArray<FBSQuestLogEntry>& Entries,
	const TArray<FBSUIMapMark>& Marks)
{
	const FBSQuestLogEntry* Entry = Entries.FindByPredicate([this](const FBSQuestLogEntry& Each) { return Each.Id == Quest; });
	if (!Entry)
	{
		Quest = NAME_None;
		bRoute = false;
		Step = Key = NAME_None;
	}
	const FBSUIMapMark* Chosen = nullptr;
	FName Next;
	bool bArea = false;
	auto Consider = [&](FName What, bool bGround)
	{
		const FBSUIMapMark* Best = nullptr;
		for (const FBSUIMapMark& Mark : Marks)
		{
			// "waits" is a reminder at the eventual recipient, never a current destination.
			if (!((Mark.QuestId == Quest && Mark.NoteWhat == What) ||
				Mark.MoreNotes.ContainsByPredicate([this, What](const FBSUIMapNote& Note)
				{ return Note.QuestId == Quest && Note.What == What; }))) continue;
			if (Mark.Key == Key && Step == What) { Best = &Mark; break; }
			const bool bBetterArea = bGround && Mark.Radius > 0.f;
			if (!Best || (bBetterArea && Best->Radius <= 0.f)
				|| (bBetterArea == (bGround && Best->Radius > 0.f) && FVector2f::DistSquared(Hero, Mark.World) < FVector2f::DistSquared(Hero, Best->World)))
			{
				Best = &Mark;
			}
		}
		if (Best && (!Chosen || What == Step))
		{
			Chosen = Best;
			Next = What;
			bArea = bGround;
		}
	};
	if (Entry && Entry->State == EBSQuestState::ReadyToTurnIn)
	{
		Consider(TEXT("turnin"), false);
	}
	else if (Entry)
	{
		for (const FBSQuestObjectiveView& Objective : Entry->Objectives)
		{
			if (!Objective.bCurrent || Objective.bDone) continue;
			Consider(Objective.Id, Objective.bArea || Objective.Type == TEXT("kill") || Objective.Type == TEXT("collect"));
		}
	}
	const bool bChanged = !Chosen || Step != Next || Key != Chosen->Key;
	bKnown = Chosen != nullptr;
	Step = Next;
	Key = Chosen ? Chosen->Key : NAME_None;
	Radius = Chosen && bArea ? Chosen->Radius : 0.f;
	Goal = Chosen ? (Radius > 0.f ? Chosen->Area : Chosen->World) : FVector2f::ZeroVector;
	const float Reach = Chosen && !Chosen->Person.IsNone() ? UBSNpcSettings::Get()->TalkRange : UBSQuestSettings::Get()->UseRange;
	bArrived = bKnown && (Radius > 0.f ? FVector2f::Distance(Hero, Goal) <= Radius
		: FVector2f::Distance(Hero, Goal) <= Reach && FMath::Abs(HeroZ - Chosen->WorldZ) <= Reach);
	if (!bKnown || bArrived || !bRoute)
	{
		Path.Reset();
		bSolved = false;
		return;
	}
	Follow(WorldContext, Hero, bChanged);
}

void FBSUIQuestGuide::Follow(const UObject* WorldContext, const FVector2f& Hero, bool bChanged)
{
	const FBSRouteGraph* Graph = Roads(WorldContext);
	if (!Graph)
	{
		Path.Reset();
		return;
	}
	// Advance only through a bend we have actually reached. Joining a nearby later leg can skip a switchback.
	if (!bChanged && bSolved && FVector2f::Distance(LastGoal, Goal) < 150.f)
	{
		if (Path.IsEmpty() && FVector2f::Distance(LastStart, Hero) < 350.f) return;
		if (Path.Num() >= 2 && (Path.Last() == Goal || GuideSafeLeg(*Graph, Path.Last(1), Goal)))
		{
			Path.Last() = Goal;
			while (Path.Num() > 2 && FVector2f::Distance(Hero, Path[1]) <= 150.f)
			{
				Path.RemoveAt(0, 1, EAllowShrinking::No);
			}
			const FVector2f D = Path[1] - Path[0];
			const float T = FMath::Clamp(FVector2f::DotProduct(Hero - Path[0], D) / FMath::Max(D.SizeSquared(), 1.f), 0.f, 1.f);
			Join = Path[0] + T * D;
			if (FVector2f::Distance(Hero, Join) <= 500.f && (Hero == Join || GuideSafeLeg(*Graph, Hero, Join))) return;
		}
	}
	Path.Reset();
	Join = Hero;
	LastStart = Hero;
	LastGoal = Goal;
	bSolved = true;
	if (!GuideRoads(*Graph, Hero, Goal, Path)) Path.Reset();
	UE_LOG(LogBrokenSky, Display, TEXT("Quest route %s %s to %s: %d points, radius %.0f cm"), *Quest.ToString(),
		*Step.ToString(), *Key.ToString(), Path.Num(), Radius);
}
