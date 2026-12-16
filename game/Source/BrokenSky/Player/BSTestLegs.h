#pragma once

#include "CoreMinimal.h"
#include "BrokenSky.h"

/**
 * A test's hero on a straight leg (BSQuestWalkXY, BSQuestWalkTo, BSNpcWalkTo): how long he has not moved, and the step
 * round somebody who stands in his way (a villager at a stall, another player, an AI player at a chair). A player would
 * walk round; a straight leg would push at that person until the test gives up. Only for tests: a player's own keys, and
 * everybody else's ways, know nothing of it.
 */
struct FBSTestLegs
{
	void Start(const FVector& Here, double Now)
	{
		Last = Here;
		MovedAt = Now;
	}

	/** Seconds since he last got 60 cm further. */
	double Held(const FVector& Here, double Now)
	{
		if (FVector::DistSquared2D(Here, Last) > FMath::Square(60.0))
		{
			Start(Here, Now);
		}
		return Now - MovedAt;
	}

	/**
	 * The way he goes now: straight on, or, when he has been held for a second, to the side: the one he is sliding to
	 * already (else the left), and after a second of that the other. As soon as he is 60 cm further he tries his way again.
	 */
	FVector Way(const FVector& Here, const FVector& Straight, double Now, float DeltaTime, const TCHAR* Order)
	{
		const double For = Held(Here, Now);
		if (For <= 1.0)
		{
			return Straight;
		}
		if (For - DeltaTime <= 1.0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s: something stands in his way at x=%.0f y=%.0f z=%.0f: he steps round it"), Order, Here.X, Here.Y, Here.Z);
		}
		const FVector Right = Straight.RotateAngleAxis(90.f, FVector::UpVector);
		const bool bSlidesRight = FVector::DotProduct(Here - Last, Right) > 5.0;
		const bool bFirst = FMath::Fmod(For - 1.0, 2.0) < 1.0;
		return Straight.RotateAngleAxis(bFirst == bSlidesRight ? 75.f : -75.f, FVector::UpVector);
	}

private:
	FVector Last = FVector::ZeroVector;
	double MovedAt = 0.0;
};
