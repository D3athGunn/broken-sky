#pragma once

#include "CoreMinimal.h"

namespace BSScenery
{
	/** Fill without stretching. Movement is limited to the extra margin, even on ultrawide or narrow screens.
	 *  A half-cycle takes Travel seconds. On a long load the pan slows, reverses and continues without a cut. */
	inline FBox2f Window(const FVector2f& Screen, const FVector2f& Image, float Seconds, float Drift, float Travel)
	{
		const float Aspect = Screen.X * Image.Y / FMath::Max(1.f, Screen.Y * Image.X);
		const FVector2f Fit(FMath::Min(Aspect, 1.f), 1.f / FMath::Max(Aspect, 1.f));
		const float Phase = UE_PI * Seconds / FMath::Max(1.f, Travel);
		const float Margin = FMath::Clamp(Drift, 0.f, 0.3f);
		const FVector2f Size = Fit * (1.f - Margin * (0.85f + 0.15f * FMath::Sin(Phase)));
		const FVector2f Offset(0.5f * (1.f - Size.X) - Fit.X * Margin * 0.33f * FMath::Cos(Phase),
			0.5f * (1.f - Size.Y));
		return FBox2f(Offset, Offset + Size);
	}
}
