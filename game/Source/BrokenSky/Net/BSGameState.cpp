#include "BSGameState.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

void ABSGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABSGameState, RealmName);
}

double ABSGameState::GetServerWorldTimeSeconds() const
{
	// (On the server, and in single player, the offset is never anything but nothing.)
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() + ClockAhead : 0.0;
}

void ABSGameState::OnRep_ReplicatedWorldTimeSecondsDouble()
{
	// (Not the engine's: this is its whole work, done anew.)
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (bClockWaits && ClockFrame != GFrameCounter)
	{
		TakeClockWord(ClockWaiting);
	}
	ClockWaiting = ReplicatedWorldTimeSecondsDouble - World->GetTimeSeconds();
	ClockFrame = GFrameCounter;
	bClockWaits = true;
	if (ClockWords == 0)
	{
		ClockAhead = ClockWaiting;   // (the first word of all: there is nothing better yet)
	}
	ServerWorldTimeSecondsDelta = static_cast<float>(ClockAhead);
}

void ABSGameState::TakeClockWord(double Ahead)
{
	constexpr double ApartLeast = 0.1;
	constexpr int32 WordsFurtherOn = 3;
	constexpr int32 WordsFurtherBack = 10;
	constexpr int32 WordsMost = 250;
	if (ClockWords > 0)
	{
		const double Middle = ClockSum / ClockWords;
		const bool bFurtherOn = Ahead > Middle;
		if (FMath::Abs(Ahead - Middle) <= ApartLeast || (ClockApart > 0 && bFurtherOn != (ClockApartSum > Middle * ClockApart)))
		{
			ClockApart = 0;
			ClockApartSum = 0.0;
		}
		if (FMath::Abs(Ahead - Middle) > ApartLeast)
		{
			++ClockApart;
			ClockApartSum += Ahead;
		}
		if (ClockApart >= (bFurtherOn ? WordsFurtherOn : WordsFurtherBack))
		{
			ClockSum = ClockApartSum;
			ClockWords = ClockApart;
			ClockAhead = ClockSum / ClockWords;
			ClockApart = 0;
			ClockApartSum = 0.0;
			++ClockReadings;
			UE_LOG(LogBrokenSky, Display, TEXT("Online: the server's clock is read anew: %.2f s %s than this client had it"), FMath::Abs(ClockAhead - Middle), bFurtherOn ? TEXT("further on") : TEXT("further back"));
			return;
		}
	}
	ClockSum += Ahead;
	++ClockWords;
	if (ClockWords > WordsMost)
	{
		// (Half the weight of what was: a slow change is followed.)
		ClockSum *= 0.5 * WordsMost / ClockWords;
		ClockWords = WordsMost / 2;
	}
	ClockAhead += (ClockSum / ClockWords - ClockAhead) * 0.5;
}
