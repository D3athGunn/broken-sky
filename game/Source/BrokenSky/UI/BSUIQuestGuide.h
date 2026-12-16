// Navigation only. The quest book and its existing map notes decide what the player knows.
#pragma once

#include "CoreMinimal.h"

struct FBSQuestLogEntry;
class FBSRouteGraph;
struct FBSUIMapMark;

struct FBSUIQuestGuide
{
	FName Quest;
	FName Step;
	FName Key;
	FVector2f Goal = FVector2f::ZeroVector;
	float Radius = 0.f;
	/** The chosen quest's own colour (UBSUIIconSubsystem::QuestColour): its route and its arrow are drawn in it. */
	FLinearColor Colour = FLinearColor(1.f, 0.67f, 0.135f);
	bool bRoute = false;
	bool bKnown = false;
	bool bArrived = false;
	// Path[0] is the original start of the current leg. Draw from the hero to Join and on to Path[1].
	FVector2f Join = FVector2f::ZeroVector;
	TArray<FVector2f> Path;

	void Choose(FName Id, FName What = NAME_None, FName Mark = NAME_None);
	void Update(const UObject* WorldContext, const FVector2f& Hero, double HeroZ, const TArray<FBSQuestLogEntry>& Entries, const TArray<FBSUIMapMark>& Marks);
	bool Matches(const FBSUIMapMark& Mark) const;
	FString Hint() const;

private:
	TSharedPtr<FBSRouteGraph> ClientRoads;
	bool bTriedRoads = false;
	FVector2f LastStart = FVector2f::ZeroVector;
	FVector2f LastGoal = FVector2f::ZeroVector;
	bool bSolved = false;
	void Follow(const UObject* WorldContext, const FVector2f& Hero, bool bChanged);
	const FBSRouteGraph* Roads(const UObject* WorldContext);
};

class FBSUIPaint;
void BSUIDrawRoute(FBSUIPaint& Paint, const FBSUIQuestGuide& Guide, const FVector2f& Hero,
	TFunctionRef<FVector2f(const FVector2f&)> Place, float Reach = 0.f);
void BSUIDrawDestination(FBSUIPaint& Paint, const FVector2f& At, float Size, const FLinearColor& Colour);
/** Colours: the chosen quest's first, then those of the other quests that want the hero at the same place. */
void BSUIDrawGoalArrow(FBSUIPaint& Paint, const FVector2f& Centre, float Reach, const FVector2f& ToGoal, TConstArrayView<FLinearColor> Colours, float WayCm);
