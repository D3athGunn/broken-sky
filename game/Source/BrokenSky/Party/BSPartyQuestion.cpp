#include "BSPartyQuestion.h"
#include "BSPartySettings.h"
#include "Engine/World.h"
#include "UObject/ObjectKey.h"

namespace
{
	/** Each world's answers (a server and its clients may share one process in the editor's play). */
	TMap<TObjectKey<UWorld>, IBSPartyAnswers*>& AllAnswers()
	{
		static TMap<TObjectKey<UWorld>, IBSPartyAnswers*> Answers;
		return Answers;
	}

	TMap<TObjectKey<UWorld>, IBSPartyFillers*>& AllFillers()
	{
		static TMap<TObjectKey<UWorld>, IBSPartyFillers*> Fillers;
		return Fillers;
	}

	IBSPartyAnswers* AnswersOf(const UWorld* World)
	{
		IBSPartyAnswers* const* Found = World ? AllAnswers().Find(TObjectKey<UWorld>(World)) : nullptr;
		return Found ? *Found : nullptr;
	}
}

void FBSPartyQuestion::SetAnswers(const UWorld* World, IBSPartyAnswers* Answers)
{
	if (!World)
	{
		return;
	}
	if (Answers)
	{
		AllAnswers().Add(TObjectKey<UWorld>(World), Answers);
	}
	else
	{
		AllAnswers().Remove(TObjectKey<UWorld>(World));
	}
}

void FBSPartyQuestion::SetFillers(const UWorld* World, IBSPartyFillers* Fillers)
{
	if (World && Fillers)
	{
		AllFillers().Add(TObjectKey<UWorld>(World), Fillers);
	}
	else if (World)
	{
		AllFillers().Remove(TObjectKey<UWorld>(World));
	}
}

IBSPartyFillers* FBSPartyQuestion::GetFillers(const UWorld* World)
{
	IBSPartyFillers* const* Found = World ? AllFillers().Find(TObjectKey<UWorld>(World)) : nullptr;
	return Found ? *Found : nullptr;
}

bool FBSPartyQuestion::AreTogether(const UWorld* World, const AActor* A, const AActor* B)
{
	const IBSPartyAnswers* Answers = AnswersOf(World);
	return Answers && A && B && A != B && Answers->AreTogether(A, B);
}

void FBSPartyQuestion::MembersNear(const UWorld* World, const AActor* Of, const FVector& Where, float Radius, TArray<AActor*>& OutHeroes)
{
	OutHeroes.Reset();
	if (const IBSPartyAnswers* Answers = AnswersOf(World))
	{
		if (Of)
		{
			Answers->MembersNear(Of, Where, Radius, OutHeroes);
		}
	}
}

int32 FBSPartyQuestion::PickLooter(const UWorld* World, const AActor* Of, const TArray<AActor*>& Takers)
{
	IBSPartyAnswers* Answers = AnswersOf(World);
	const int32 Index = Answers && Of && Takers.Num() > 0 ? Answers->PickLooter(Of, Takers) : 0;
	return Takers.IsValidIndex(Index) ? Index : 0;
}

bool FBSPartyQuestion::IsFiller(const UWorld* World, const AActor* Hero)
{
	const IBSPartyAnswers* Answers = AnswersOf(World);
	return Answers && Hero && Answers->IsFiller(Hero);
}

float FBSPartyQuestion::KillShareRadius()
{
	return UBSPartySettings::Get()->KillShareRadius;
}
