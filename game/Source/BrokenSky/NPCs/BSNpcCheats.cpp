#include "BSNpcCheats.h"
#include "BSHeroCharacter.h"
#include "BSNpcCharacter.h"
#include "BSNpcData.h"
#include "BSNpcSubsystem.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "GameFramework/PlayerController.h"

void UBSNpcCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSNpcCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSNpcCheats>(Manager));
		}
	}));
}

UBSNpcSubsystem* UBSNpcCheats::GetPeople() const
{
	return UBSNpcSubsystem::Get(this);
}

void UBSNpcCheats::BSNpcStart(FName Filter)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		const int32 Count = People->StartPeople(Filter);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcStart %s: %d people"), Filter.IsNone() ? TEXT("all") : *Filter.ToString(), Count);
	}
}

void UBSNpcCheats::BSNpcStartAt(FName Filter, float DesignX, float DesignY, float LevelX, float LevelY, float Scale)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		const int32 Count = People->StartPeopleFramed(Filter, FVector2D(DesignX, DesignY), FVector2D(LevelX, LevelY), FMath::Max(Scale, 0.01f));
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcStartAt %s: %d people"), Filter.IsNone() ? TEXT("all") : *Filter.ToString(), Count);
	}
}

void UBSNpcCheats::BSNpcClear()
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		People->ClearPeople();
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcClear: everyone is gone"));
	}
}

void UBSNpcCheats::BSNpcStatus(int32 Everyone)
{
	if (const UBSNpcSubsystem* People = GetPeople())
	{
		People->LogStatus(Everyone != 0);
	}
}

void UBSNpcCheats::BSNpcGoto(const FString& Who, float Distance)
{
	UBSNpcSubsystem* People = GetPeople();
	const int32 Index = People ? People->FindPersonByWord(Who) : INDEX_NONE;
	if (!People || Index == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNpcGoto: nobody called '%s' is in the level"), *Who);
		return;
	}
	const FBSNpcSpec& Spec = People->GetData().Npcs[People->GetPeople()[Index].Spec];
	const bool bOk = People->PutPlayerAt(Spec.Id, Distance);
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcGoto: the hero stands %.0f cm in front of %s (%s)"), Distance, *Spec.Name, *Spec.Id.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNpcGoto: could not put the hero at %s (no hero, or no ground there)"), *Spec.Name);
	}
}

void UBSNpcCheats::BSNpcWalkTo(const FString& Who, float StopDistance)
{
	UBSNpcSubsystem* People = GetPeople();
	const int32 Index = People ? People->FindPersonByWord(Who) : INDEX_NONE;
	if (!People || Index == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNpcWalkTo: nobody called '%s' is in the level"), *Who);
		return;
	}
	const FBSNpcSpec& Spec = People->GetData().Npcs[People->GetPeople()[Index].Spec];
	if (People->WalkPlayerTo(Spec.Id, StopDistance))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcWalkTo: the hero sets off for %s, %.0f cm away"), *Spec.Name, People->GetPeople()[Index].PlayerDistance);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNpcWalkTo: the player has no hero"));
	}
}

void UBSNpcCheats::BSNpcTalk(const FString& Who)
{
	UBSNpcSubsystem* People = GetPeople();
	const int32 Index = People ? People->FindPersonByWord(Who) : INDEX_NONE;
	if (!People || Index == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNpcTalk: nobody called '%s' is in the level"), *Who);
		return;
	}
	const FBSNpcPerson& Person = People->GetPeople()[Index];
	const FBSNpcSpec& Spec = People->GetData().Npcs[Person.Spec];
	ABSNpcCharacter* Body = Person.Body.Get();
	const bool bOk = Body && People->TalkTo(Body);
	UE_LOG(LogBrokenSky, Display, TEXT("BSNpcTalk %s: %s; talking with %s"), *Spec.Name,
		!Body ? TEXT("no body (too far)") : (bOk ? TEXT("the exchange is open") : TEXT("refused")), People->IsTalking() ? *People->GetTalkNpcId().ToString() : TEXT("nobody"));
}

void UBSNpcCheats::BSNpcKey()
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		// The key itself: the interface's one choice among everything in reach (a person, a thing of a quest, a seat).
		const bool bOk = People->PressTalkKey();
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcKey: %s; talking with %s"), bOk ? TEXT("the key did what the prompt said") : TEXT("nobody and nothing in reach"),
			People->IsTalking() ? *People->GetTalkNpcId().ToString() : TEXT("nobody"));
	}
}

void UBSNpcCheats::BSNpcClick(const FString& Who, const FString& Button)
{
	UBSNpcSubsystem* People = GetPeople();
	const APlayerController* Controller = GetPlayerController();
	const int32 Index = People ? People->FindPersonByWord(Who) : INDEX_NONE;
	if (!People || !Controller || Index == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNpcClick: nobody called '%s' is in the level"), *Who);
		return;
	}
	const FBSNpcPerson& Person = People->GetPeople()[Index];
	const FBSNpcSpec& Spec = People->GetData().Npcs[Person.Spec];
	const ABSNpcCharacter* Body = Person.Body.Get();
	FVector2D At;
	if (!Body || !Controller->ProjectWorldLocationToScreen(Body->GetActorLocation() + FVector(0.0, 0.0, 20.0), At))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcClick %s: not on the screen (%s)"), *Spec.Name, Body ? TEXT("behind the camera") : TEXT("no body"));
		return;
	}
	const bool bRight = !Button.StartsWith(TEXT("l"), ESearchCase::IgnoreCase);
	const bool bOk = bRight ? People->InteractAtScreen(static_cast<float>(At.X), static_cast<float>(At.Y)) : People->SelectAtScreen(static_cast<float>(At.X), static_cast<float>(At.Y));
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	const AActor* Target = Interface ? Interface->GetTarget() : nullptr;
	// A person is a unit with a person's id and a hero's identity (IBSNameplateUnit): their name is that identity's.
	const IBSNameplateUnit* Plated = Cast<IBSNameplateUnit>(Target);
	const FBSHeroIdentity* TargetNpc = (Plated && !Plated->GetPersonId().IsNone()) ? Plated->GetHeroIdentity() : nullptr;
	UE_LOG(LogBrokenSky, Display, TEXT("BSNpcClick %s: a %s click at %.0f %.0f on the screen, %s; the interface's target is %s; talking with %s"), *Spec.Name, bRight ? TEXT("right") : TEXT("left"), At.X, At.Y,
		bOk ? TEXT("taken") : TEXT("not taken"), TargetNpc ? *TargetNpc->Name : (Target ? *Target->GetName() : TEXT("nobody")),
		People->IsTalking() ? *People->GetTalkNpcId().ToString() : TEXT("nobody"));
}

void UBSNpcCheats::BSNpcBye(int32 Farewell)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		const FName Who = People->GetTalkNpcId();
		People->EndTalk(Farewell != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcBye: the exchange with %s is over"), Who.IsNone() ? TEXT("nobody") : *Who.ToString());
	}
}

void UBSNpcCheats::BSNpcSay(const FString& Who, const FString& Kind)
{
	UBSNpcSubsystem* People = GetPeople();
	const int32 Index = People ? People->FindPersonByWord(Who) : INDEX_NONE;
	EBSNpcLineKind LineKind = EBSNpcLineKind::Bark;
	if (!People || Index == INDEX_NONE || !FBSNpcData::ParseKind(Kind, LineKind))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNpcSay: nobody called '%s' is in the level, or '%s' is not a kind of line"), *Who, *Kind);
		return;
	}
	const FBSNpcSpec& Spec = People->GetData().Npcs[People->GetPeople()[Index].Spec];
	const bool bOk = People->SayLine(Spec.Id, LineKind, NAME_None);
	UE_LOG(LogBrokenSky, Display, TEXT("BSNpcSay %s %s: %s"), *Spec.Name, *Kind, bOk ? TEXT("said and heard") : TEXT("no such line fits, or nobody heard"));
}

void UBSNpcCheats::BSNpcNowAndThen(const FString& Who, int32 Expect)
{
	UBSNpcSubsystem* People = GetPeople();
	const int32 Index = People ? People->FindPersonByWord(Who) : INDEX_NONE;
	if (!People || Index == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNpcNowAndThen: nobody called '%s' is in the level"), *Who);
		return;
	}
	const FBSNpcSpec& Spec = People->GetData().Npcs[People->GetPeople()[Index].Spec];
	if (Expect < 0)
	{
		if (People->IsNowAndThenPlaying(Index))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNpcNowAndThen %s: %s plays already (its own time came)"), *Spec.Name, *Spec.NowAndThen.ToString());
		}
		else if (People->PlayNowAndThenAt(Index, UBSNpcSubsystem::ENowAndThenWhy::Asked))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNpcNowAndThen %s: %s plays"), *Spec.Name, *Spec.NowAndThen.ToString());
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNpcNowAndThen %s: '%s' does not play (no such clip, no body, or he is talked to)"), *Spec.Name, *Spec.NowAndThen.ToString());
		}
		return;
	}
	if (Expect >= 2)
	{
		// 2: he has played it with his line at least once since his body came; 3: when his own clock came round, at least
		// once. Each is counted alone (the judge's read of 6 Dec: one count for both let a broken line pass).
		using EWhy = UBSNpcSubsystem::ENowAndThenWhy;
		const EWhy Why = Expect == 2 ? EWhy::Line : EWhy::Clock;
		const TCHAR* WhyWord = Expect == 2 ? TEXT("with his line") : TEXT("by his own clock");
		const int32 Times = People->GetNowAndThenCount(Index, Why);
		const int32 Other = People->GetNowAndThenCount(Index, Expect == 2 ? EWhy::Clock : EWhy::Line);
		// 2 marks his clock's count; 3 wants one more than that mark.
		const int32 Least = Expect == 3 ? FMath::Max(NowAndThenClockMark, 0) + 1 : 1;
		if (Expect == 2)
		{
			NowAndThenClockMark = Other;
		}
		if (Expect <= 3 && Times >= Least)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNpcNowAndThen %s %d: yes, %s played %s %d times (%d otherwise)"), *Spec.Name, Expect, *Spec.NowAndThen.ToString(), WhyWord, Times, Other);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNpcNowAndThen %s %d: NO, %s played %s %d times (%d otherwise; Expect is -1, 0, 1, 2 or 3)"), *Spec.Name, Expect, *Spec.NowAndThen.ToString(), WhyWord, Times, Other);
		}
		return;
	}
	const bool bPlays = People->IsNowAndThenPlaying(Index);
	if (bPlays == (Expect != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcNowAndThen %s %d: yes, %s %s"), *Spec.Name, Expect, *Spec.NowAndThen.ToString(), bPlays ? TEXT("plays") : TEXT("does not play"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNpcNowAndThen %s %d: NO, %s %s"), *Spec.Name, Expect, *Spec.NowAndThen.ToString(), bPlays ? TEXT("plays") : TEXT("does not play"));
	}
}

void UBSNpcCheats::BSNpcReact(FName Trigger)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		const bool bOk = People->React(Trigger);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcReact %s: %s"), *Trigger.ToString(), bOk ? TEXT("someone said a line") : TEXT("nobody in earshot has a line for it"));
	}
}

void UBSNpcCheats::BSNpcTalkScene(FName TalkId)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		const bool bAny = TalkId.IsNone() || TalkId == TEXT("any");
		const bool bOk = People->PlayTalk(bAny ? NAME_None : TalkId);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcTalkScene %s: %s"), bAny ? TEXT("any") : *TalkId.ToString(), bOk ? TEXT("begins") : TEXT("its speakers are not both in earshot (or no such talk)"));
	}
}

void UBSNpcCheats::BSNpcScene(FName SceneId)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		const bool bOk = People->PlayScene(SceneId);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcScene %s: %s"), *SceneId.ToString(), bOk ? TEXT("begins") : TEXT("its teller is not in earshot (or no such scene)"));
	}
}

void UBSNpcCheats::BSNpcState(FName State, int32 On)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		People->SetWorldState(State, On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcState %s: %s"), *State.ToString(), People->HasWorldState(State) ? TEXT("on") : TEXT("off"));
	}
}

void UBSNpcCheats::BSNpcLog(int32 On)
{
	if (UBSNpcSubsystem* People = GetPeople())
	{
		People->SetLogEvents(On != 0);
	}
}

void UBSNpcCheats::BSNpcClass(FName ClassId)
{
	const APlayerController* Controller = GetPlayerController();
	if (ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr)
	{
		Cast<IBSHeroPawn>(Hero)->EditIdentity().ClassId = ClassId;
		UE_LOG(LogBrokenSky, Display, TEXT("BSNpcClass: the hero is a %s"), *ClassId.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNpcClass: the player has no hero"));
	}
}

void UBSNpcCheats::BSNpcPatrols(int32 ExpectTurns)
{
	if (const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this))
	{
		People->LogPatrols(ExpectTurns);
	}
}
