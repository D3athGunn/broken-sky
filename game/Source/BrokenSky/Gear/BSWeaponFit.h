#pragma once

#include "CoreMinimal.h"

// Small visual adjustments in the local frame of the grip. The hand and the item pivot stay together.
namespace BSWeaponFit
{
	// Socket-relative solution for the original rigid mesh. Only the shield can
	// tuck in on the back. A running arm may require more room behind the jacket.
	struct FPlacement
	{
		FTransform Place;
		FVector RunDelta;
		double Scale = 1.;
	};

	const FPlacement* Find(FName Body, FName Jacket, bool bCloak, FName Socket, FName Piece);

	inline float DaggerTurn(bool bRight, bool bStowed)
	{
		return (bRight ? 1.f : -1.f) * (bStowed ? 34.f : 32.f);
	}

	inline FVector BowOffset(FName Body, FName Socket)
	{
		static const FName Man(TEXT("SK_WarPigMan")), Woman(TEXT("SK_WarPigWoman")), Bow(TEXT("Gear_BackBow"));
		if (Socket != Bow || (Body != Man && Body != Woman))
		{
			return FVector::ZeroVector;
		}
		// Both sockets on Spine2 have yaw -150.11 and roll 90. Slide the lower limb past
		// the tail, 11 cm towards the quiver, without lifting either end away from the coat.
		return FVector(9.54, 0., -5.48);
	}
}
