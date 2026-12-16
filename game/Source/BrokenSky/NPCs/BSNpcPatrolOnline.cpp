// The riders of a patrol online (lane online, 14 Dec 2026): the road wardens and Raathun ride on a realm as they do in
// single player, at the same place for everyone, and nothing about them goes over the line. Each machine makes the same
// road from the same data, and where on it a rider is follows from the server's clock alone, which every joined client
// knows (AGameStateBase::GetServerWorldTimeSeconds). The server holds their places with no body, as it holds everyone's.
// In single player they go on as before (UpdatePatrols in BSNpcSubsystem.cpp): there the hero may stop them.
//
// A window's own exchange is that window's alone: while its player talks to a rider, the pair waits in that window, and
// afterwards rides a little faster until it is where everybody else sees it (FBSNpcPerson::PatrolClock).

#include "BSNpcSubsystem.h"
#include "BSAIPlayerData.h"
#include "BSAIPlayerSettings.h"
#include "BSAIPlayerSubsystem.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNpcCharacter.h"
#include "BSNpcSettings.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"

namespace BSNpcPatrolRules
{
	/** A rider's clock catches up by at most so much of the time's own pace, and waits by at most so much. */
	constexpr double FasterMost = 0.6;
	constexpr double SlowerMost = 0.5;

	/** Where a rider is at a time of the clock. */
	struct FMoment
	{
		double At = 0.0;
		int32 Way = 1;
		bool bRests = false;
		int32 Turns = 0;
	};

	/** A leg of the way and the rest at its end, over and over, by turns out and back. The first pair begins at the near
	 *  end, the second at the far end; the second rider of a pair sets out so many seconds after the first. */
	FMoment MomentAt(double Length, double Speed, double Rest, bool bFarPair, double Behind, double Clock)
	{
		const double Leg = Length / FMath::Max(Speed, 1.0);
		const double Half = Leg + FMath::Max(Rest, 0.0);
		const double Gone = FMath::Max(Clock - Behind, 0.0);
		const int64 Legs = static_cast<int64>(FMath::FloorToDouble(Gone / Half));
		const double In = Gone - static_cast<double>(Legs) * Half;
		const bool bAtEnd = In >= Leg;
		const bool bOut = (Legs % 2 == 0) != bFarPair;
		const double Along = FMath::Min(In * Speed, Length);
		FMoment Moment;
		Moment.At = bOut ? Along : Length - Along;
		// (At the end he has turned round already, and rests.)
		Moment.Way = bOut != bAtEnd ? 1 : -1;
		Moment.bRests = bAtEnd || Clock < Behind;
		Moment.Turns = static_cast<int32>(FMath::Min<int64>(Legs + (bAtEnd ? 1 : 0), MAX_int32));
		return Moment;
	}
}

bool UBSNpcSubsystem::PatrolClock(double& OutClock) const
{
	// (On a joined client the game's state comes with the server's time in it. Before that nobody rides there: a rider
	// put somewhere by this machine's own time would have to be set elsewhere a moment later.)
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	OutClock = State ? State->GetServerWorldTimeSeconds() : 0.0;
	return State != nullptr;
}

void UBSNpcSubsystem::FindPatrolRoads()
{
	if (bPatrolRoadsAsked)
	{
		return;
	}
	bPatrolRoadsAsked = true;
	const bool bAnyone = People.ContainsByPredicate([this](const FBSNpcPerson& Person)
	{
		const FBSNpcSpec& Spec = Data.Npcs[Person.Spec];
		return Spec.PatrolBetween.Num() > 1 && Person.Copy >= Spec.PatrolFromCopy;
	});
	if (!bAnyone)
	{
		return;
	}
	// The roads are the AI players' own, made here from the same files and let go again: a joined client keeps no crowd,
	// and a server may run without one. (Chance is only in the places to sit and stand, never in a road.)
	const double Began = FPlatformTime::Seconds();
	const UBSAIPlayerSettings* Files = UBSAIPlayerSettings::Get();
	FBSRouteGraph Roads;
	FRandomStream Chance(1);
	FString Error;
	if (!BSAIPlayerDataIO::BuildZoneGraph(Roads, BSAIPlayerDataIO::DataPath(Files->ZonePlanFile), BSAIPlayerDataIO::DataPath(TEXT("zone_data.json")), BSAIPlayerDataIO::DataPath(Files->PlacesFile), Chance, Error))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("People: no roads for the patrols (%s): their riders stand at their posts"), *Error);
		return;
	}
	for (FBSNpcPerson& Person : People)
	{
		const FBSNpcSpec& Spec = Data.Npcs[Person.Spec];
		if (Spec.PatrolBetween.Num() < 2 || Person.Copy < Spec.PatrolFromCopy)
		{
			continue;
		}
		const FVector2D A = DesignToLevel(Spec.PatrolBetween[0]);
		const FVector2D B = DesignToLevel(Spec.PatrolBetween.Last());
		Person.bPatrols = Roads.FindPath(FVector(A.X, A.Y, 0.0), FVector(B.X, B.Y, 0.0), Person.Patrol, 150.f) && Person.Patrol.Length >= 1000.f;
		const int32 Rider = Person.Copy - Spec.PatrolFromCopy;
		Person.PatrolBeside = (Rider % 2 == 1 ? 0.5f : -0.5f) * static_cast<float>(Settings->PatrolPair.Y);
		Person.PatrolClock = -1.0;
		UE_LOG(LogBrokenSky, Display, TEXT("People: %s #%d %s a patrol of %.0f m by the server's clock, from x=%.0f y=%.0f to x=%.0f y=%.0f and back"), *Spec.Name, Person.Copy + 1,
			Person.bPatrols ? TEXT("rides") : TEXT("finds no road for"), Person.Patrol.Length / 100.f, A.X, A.Y, B.X, B.Y);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("People: the patrols' roads took %.0f ms"), (FPlatformTime::Seconds() - Began) * 1000.0);
}

bool UBSNpcSubsystem::PatrolPlaceAt(const FBSNpcPerson& Person, double Clock, FVector& OutAt, FVector& OutHeading, bool& bOutRests) const
{
	if (!Person.bPatrols || !Settings || !Data.Npcs.IsValidIndex(Person.Spec))
	{
		return false;
	}
	const int32 Rider = Person.Copy - Data.Npcs[Person.Spec].PatrolFromCopy;
	const double Speed = FMath::Max(Settings->PatrolSpeed, 1.f);
	const double Behind = Rider % 2 == 1 ? Settings->PatrolPair.X / Speed : 0.0;
	const BSNpcPatrolRules::FMoment Moment = BSNpcPatrolRules::MomentAt(Person.Patrol.Length, Speed, Settings->PatrolRestSeconds, (Rider / 2) % 2 == 1, Behind, Clock);
	FVector Dir;
	float HalfWidth = 0.f;
	bool bRide = false;
	Person.Patrol.Sample(static_cast<float>(Moment.At), OutAt, Dir, HalfWidth, bRide);
	// He looks, and keeps his side of the road, by the way a step behind him and a step before him: at a sharp bend the
	// road's own direction turns at one point, and his side of it would swing him back against his face.
	constexpr double Look = 150.0;
	FVector Back;
	FVector Front;
	FVector Unused;
	float Wide = 0.f;
	Person.Patrol.Sample(static_cast<float>(FMath::Max(Moment.At - Look, 0.0)), Back, Unused, Wide, bRide);
	Person.Patrol.Sample(static_cast<float>(FMath::Min(Moment.At + Look, static_cast<double>(Person.Patrol.Length))), Front, Unused, Wide, bRide);
	const FVector Along(Front.X - Back.X, Front.Y - Back.Y, 0.0);
	Dir = Along.SizeSquared() > 100.0 ? Along.GetUnsafeNormal() : Dir;
	const float Room = FMath::Max(HalfWidth - 90.f, 0.f);
	OutAt += FVector(-Dir.Y, Dir.X, 0.0) * static_cast<double>(FMath::Clamp(Person.PatrolBeside, -Room, Room));
	OutHeading = Dir * static_cast<double>(Moment.Way);
	bOutRests = Moment.bRests;
	return true;
}

double UBSNpcSubsystem::FlatDistanceToPatrol(const FBSNpcPerson& Person, const FVector& Origin) const
{
	double Nearest = TNumericLimits<double>::Max();
	const FVector Flat(Origin.X, Origin.Y, 0.0);
	for (int32 Index = 1; Index < Person.Patrol.Points.Num(); ++Index)
	{
		const FVector& A = Person.Patrol.Points[Index - 1].Pos;
		const FVector& B = Person.Patrol.Points[Index].Pos;
		Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(Flat, FVector(A.X, A.Y, 0.0), FVector(B.X, B.Y, 0.0)));
	}
	return Nearest;
}

void UBSNpcSubsystem::UpdatePatrolsOnline(float DeltaTime)
{
	const UWorld* World = GetWorld();
	double Clock = 0.0;
	if (!World || FBSAIBefore::Is() || !PatrolClock(Clock))
	{
		return;
	}
	FindPatrolRoads();
	PatrolClockSeen = Clock;
	const UBSAIPlayerSubsystem* Ground = nullptr;
	for (int32 Index = 0; Index < People.Num(); ++Index)
	{
		FBSNpcPerson& Person = People[Index];
		if (!Person.bPatrols)
		{
			continue;
		}
		const FBSNpcSpec& Spec = Data.Npcs[Person.Spec];
		const int32 Pair = (Person.Copy - Spec.PatrolFromCopy) / 2;
		ABSNpcCharacter* Body = Person.Body.Get();
		UBSMountComponent* Mount = Body ? Body->GetMountComponent() : nullptr;
		const bool bNoMountYet = Body && !Spec.PatrolMount.IsNone() && (!Mount || !Mount->HasMount());
		const bool bPairTalks = People.IsValidIndex(TalkPerson) && People[TalkPerson].Spec == Person.Spec
			&& People[TalkPerson].Copy >= Spec.PatrolFromCopy && (People[TalkPerson].Copy - Spec.PatrolFromCopy) / 2 == Pair;
		const bool bWaits = bPairTalks || bNoMountYet;

		// His clock in this window. With no body here it is everybody's: nobody sees him set. With one it stands while he
		// waits, and afterwards runs a little faster until it is everybody's again, however long he was held: before a
		// player's eyes he is never set elsewhere.
		const double Late = Clock - Person.PatrolClock;
		double Pace = 0.0;
		Person.bPatrolWaits = bWaits;
		if (!Body || Person.PatrolClock < 0.0)
		{
			Person.PatrolJumps += Person.bPatrolSeen && FMath::Abs(Late) > DeltaTime + 1.0 ? 1 : 0;
			Person.PatrolClock = Clock;
		}
		else if (!bWaits)
		{
			Pace = 1.0 + FMath::Clamp((Late - DeltaTime) * 0.5, -BSNpcPatrolRules::SlowerMost, BSNpcPatrolRules::FasterMost);
			Person.PatrolClock += Pace * DeltaTime;
		}
		FVector At;
		FVector Heading;
		bool bRests = false;
		Person.bPatrolSeen = Body != nullptr;
		PatrolPlaceAt(Person, Person.PatrolClock, At, Heading, bRests);
		const float Yaw = static_cast<float>(Heading.Rotation().Yaw);
		if (!Body)
		{
			Person.Pos = At;
			Person.SpotYaw = Yaw;
			Person.bGrounded = false;   // (its height is found when a body is made)
			continue;
		}
		if (bNoMountYet && World->GetTimeSeconds() >= Person.NextMountTry)
		{
			Person.NextMountTry = World->GetTimeSeconds() + 1.0;
			if (!(Mount && Mount->MountById(Spec.PatrolMount)) && ++Person.PatrolMountTries == 10)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("People: %s #%d has no mount '%s' after ten calls: he waits on foot"), *Spec.Name, Person.Copy + 1, *Spec.PatrolMount.ToString());
			}
		}
		// The ground under him as in single player: the land, a low top, a bridge's deck, near the height he had. With
		// none found he keeps his height: his place over the ground is the clock's.
		Ground = Ground ? Ground : UBSAIPlayerSubsystem::Get(this);
		FVector Under;
		if (Ground && Ground->FindWayGround(At, Person.bGrounded, static_cast<float>(Person.Pos.Z), Under))
		{
			Person.Pos = FVector(At.X, At.Y, Under.Z);
			Person.bGrounded = true;
		}
		else
		{
			Person.Pos = FVector(At.X, At.Y, Person.Pos.Z);
		}
		const FVector Stand = Person.Pos + FVector(0.0, 0.0, Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (Index == TalkPerson)
		{
			Body->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);   // (the exchange turns him)
		}
		else
		{
			Person.SpotYaw = Yaw;
			Body->SetActorLocationAndRotation(Stand, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Body->SetFacingYaw(Yaw);
		}
		if (UCharacterMovementComponent* Move = Body->GetCharacterMovement())
		{
			Move->Velocity = bWaits || bRests ? FVector::ZeroVector : Heading * (static_cast<double>(Settings->PatrolSpeed) * Pace);
		}
	}
}

FString UBSNpcSubsystem::DescribeRiders(FRidersHere& Out) const
{
	// (By the clock the riders were last moved by: after a long frame the clock itself is a second on.)
	Out = FRidersHere();
	const double Clock = PatrolClockSeen;
	FString All;
	for (const FBSNpcPerson& Person : People)
	{
		FVector At;
		FVector Heading;
		bool bRests = false;
		if (!PatrolPlaceAt(Person, Clock, At, Heading, bRests))
		{
			continue;
		}
		const double Off = FVector::Dist2D(At, Person.Pos);
		Out.Off += Off > 150.0 ? 1 : 0;
		Out.Jumps += Person.PatrolJumps;
		const ABSNpcCharacter* Body = Person.Body.Get();
		const UBSMountComponent* Mount = Body ? Body->GetMountComponent() : nullptr;
		Out.Seen += Mount && Mount->HasMount() && FVector::Dist2D(Body->GetActorLocation(), Person.Pos) <= 5.0 ? 1 : 0;
		Out.Held += Body && Person.bPatrolWaits ? 1 : 0;
		All += FString::Printf(TEXT("%s%s#%d x=%.0f y=%.0f %s off=%.0f body=%d saddle=%d body_at=%.0f,%.0f"), All.IsEmpty() ? TEXT("") : TEXT(" | "), *Data.Npcs[Person.Spec].Id.ToString(), Person.Copy, Person.Pos.X, Person.Pos.Y,
			bRests ? TEXT("rests") : TEXT("rides"), Off, Body ? 1 : 0, Mount && Mount->HasMount() ? 1 : 0, Body ? Body->GetActorLocation().X : 0.0, Body ? Body->GetActorLocation().Y : 0.0);
	}
	return All;
}

bool UBSNpcSubsystem::FindRider(FName NpcId, int32 Copy, float AheadSeconds, FVector& OutAt, FVector& OutHeading, bool& bOutRests) const
{
	double Clock = 0.0;
	for (const FBSNpcPerson& Person : People)
	{
		if (Person.Copy == Copy && Data.Npcs.IsValidIndex(Person.Spec) && Data.Npcs[Person.Spec].Id == NpcId)
		{
			return PatrolClock(Clock) && PatrolPlaceAt(Person, Clock + AheadSeconds, OutAt, OutHeading, bOutRests);
		}
	}
	return false;
}

bool UBSNpcSubsystem::CheckPatrolRule(FString& OutWhat) const
{
	// Two whole rounds of every rider, a tenth of a second at a time, from before the second of a pair sets out: he never
	// goes faster than his pace, looks the way he goes, stands only while he rests, rests the time it says at each end,
	// and is back where he began after a round.
	bool bHolds = true;
	int32 Riders = 0;
	for (const FBSNpcPerson& Person : People)
	{
		if (!Person.bPatrols)
		{
			continue;
		}
		++Riders;
		constexpr double Step = 0.1;
		const double Speed = FMath::Max(Settings->PatrolSpeed, 1.f);
		const double Round = 2.0 * (Person.Patrol.Length / Speed + Settings->PatrolRestSeconds);
		FVector Was;
		FVector WasHeading;
		bool bWasRest = false;
		PatrolPlaceAt(Person, 0.0, Was, WasHeading, bWasRest);
		double Rested = 0.0;
		double Fastest = 0.0;
		int32 Backwards = 0;
		int32 Rests = 0;
		// How near he comes to each end of the road, and his shortest and longest rest.
		const FVector Ends[2] = { Person.Patrol.Points[0].Pos, Person.Patrol.Points.Last().Pos };
		double ToEnd[2] = { TNumericLimits<double>::Max(), TNumericLimits<double>::Max() };
		double ThisRest = 0.0;
		double ShortRest = TNumericLimits<double>::Max();
		double LongRest = 0.0;
		for (double Clock = Step; Clock <= 2.0 * Round + 5.0; Clock += Step)
		{
			FVector At;
			FVector Heading;
			bool bRests = false;
			PatrolPlaceAt(Person, Clock, At, Heading, bRests);
			const FVector Moved(At.X - Was.X, At.Y - Was.Y, 0.0);
			// (At a bend his lane beside the road's line swings round with his look: that much is not his pace.)
			if (bRests && bWasRest)
			{
				Fastest = FMath::Max(Fastest, Moved.Size() > 0.5 ? 1.e6 : 0.0);
			}
			else if (Moved.Size() > 5.0 && FVector::DotProduct(Moved.GetSafeNormal(), WasHeading) < 0.0 && FVector::DotProduct(Moved.GetSafeNormal(), Heading) < 0.0)
			{
				++Backwards;
			}
			// (He turns round at an end without changing his side of the road: only the road's own bend is taken off.)
			Fastest = FMath::Max(Fastest, Moved.Size() - FMath::Abs(Person.PatrolBeside) * FMath::Min((Heading - WasHeading).Size(), (Heading + WasHeading).Size()));
			Rested += bRests ? Step : 0.0;
			for (int32 End = 0; End < 2; ++End)
			{
				ToEnd[End] = FMath::Min(ToEnd[End], FVector::Dist2D(At, Ends[End]));
			}
			if (bRests)
			{
				ThisRest += Step;
			}
			else if (bWasRest)
			{
				// (The second of a pair waits first until the first is ahead of him: that is no rest at an end.)
				ShortRest = Rests >= 1 ? FMath::Min(ShortRest, ThisRest) : ShortRest;
				LongRest = FMath::Max(LongRest, ThisRest);
				ThisRest = 0.0;
			}
			Rests += bRests && !bWasRest ? 1 : 0;
			Was = At;
			WasHeading = Heading;
			bWasRest = bRests;
		}
		FVector First;
		FVector Again;
		bool bRests = false;
		PatrolPlaceAt(Person, 40.0, First, WasHeading, bRests);
		PatrolPlaceAt(Person, 40.0 + Round, Again, WasHeading, bRests);
		const bool bGood = Fastest <= Speed * Step * 1.2 + 1.0 && Backwards == 0 && Rests >= 4 && Rests <= 5
			&& FMath::Abs(Rested - 4.0 * Settings->PatrolRestSeconds) <= Settings->PatrolRestSeconds && FVector::Dist2D(First, Again) <= 5.0
			&& FMath::Max(ToEnd[0], ToEnd[1]) <= FMath::Abs(Person.PatrolBeside) + 60.0
			&& FMath::Abs(ShortRest - Settings->PatrolRestSeconds) <= 0.25 && FMath::Abs(LongRest - Settings->PatrolRestSeconds) <= 0.25;
		bHolds &= bGood;
		OutWhat += FString::Printf(TEXT("%s%s#%d: a round of %.1f s, %d rests of %.1f s in all in two rounds (%.1f to %.1f s), %.0f and %.0f cm from the road's ends, at most %.0f cm in a tenth of a second, %d steps against his face, %.0f cm off after a round%s"), OutWhat.IsEmpty() ? TEXT("") : TEXT("; "),
			*Data.Npcs[Person.Spec].Id.ToString(), Person.Copy, Round, Rests, Rested, ShortRest, LongRest, ToEnd[0], ToEnd[1], Fastest, Backwards, FVector::Dist2D(First, Again), bGood ? TEXT("") : TEXT(" (NOT as it should be)"));
	}
	return bHolds && Riders > 0;
}
