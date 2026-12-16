#pragma once

#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSUIPaint.h"

namespace BSUIRewards
{
	// A notice drawn before the final level can still be on the board when its owner reaches the cap.
	inline bool CanEarnExperience(const UObject* Context)
	{
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(Context);
		const UBSCombatComponent* Hero = Combat ? Combat->GetPlayerCombat() : nullptr;
		return !Hero || Hero->GetExperienceForNextLevel() > 0;
	}

	inline float Amounts(FBSUIPaint& Paint, int32 Experience, int32 Silver, float X, float Y, const FLinearColor& Ink)
	{
		const FBSUITypeStyle& Type = Paint.Style.Type(TEXT("body.bold"));
		auto Sum = [&](FName Icon, int32 Count)
		{
			if (Count <= 0)
			{
				return;
			}
			const FString Number = FString::FromInt(Count);
			const float Width = Paint.Measure(Number, Type.Font) + 4.f;
			Paint.Piece(Icon, FBox2f(FVector2f(X, Y), FVector2f(X + 21.f, Y + 21.f)));
			X += 26.f;
			Paint.Text(Number, Type, FBox2f(FVector2f(X, Y - 1.f), FVector2f(X + Width, Y + 22.f)), Ink, EBSUIAlign::Left, false);
			X += Width + 16.f;
		};
		Sum(TEXT("orn_star"), Experience);
		Sum(TEXT("coin_silver"), Silver);
		return X;
	}
}
