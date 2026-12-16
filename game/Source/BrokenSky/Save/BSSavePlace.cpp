#include "BSSavePlace.h"
#include "BSHeroPawn.h"
#include "BSMoveSubsystem.h"
#include "BSSaveSubsystem.h"
#include "BSWorldEdge.h"
#include "BrokenSky.h"
#include "Return/BSReturnSettings.h"
#include "Return/BSReturnSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

FBSSavePlace FBSSavePlace::Find(const UWorld* World, const ACharacter* Hero, const FString& Name, const FVector& Saved)
{
	double X = Saved.X, Y = Saved.Y, Z = Saved.Z;
	FBSSavePlace Out;
	FVector& Ground = Out.Ground;
	Ground = Saved;
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("BSSavePlace"), false, Hero);
	const FCollisionObjectQueryParams Static(ECC_WorldStatic);
	const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = Hero->GetCapsuleComponent()->GetScaledCapsuleRadius();
	// light-009: the world ends at the big map's frame (UBSWorldEdgeSubsystem). A hero saved beyond its wall (in a build
	// before it) is brought inside, 10 m in from the wall, onto the first thing under the sky there; the checks below
	// then put him on the nearest open ground when that is no place to stand.
	if (UBSWorldEdgeSettings::Get()->bEnabled)
	{
		const FBox2D Land = UBSWorldEdgeSubsystem::PlayableFromSettings();
		if (!Land.IsInside(FVector2D(X, Y)))
		{
			const double InsetCm = 1000.0;
			const double InX = FMath::Clamp(X, Land.Min.X + InsetCm, Land.Max.X - InsetCm);
			const double InY = FMath::Clamp(Y, Land.Min.Y + InsetCm, Land.Max.Y - InsetCm);
			FHitResult Top;
			const double InZ = World->LineTraceSingleByObjectType(Top, FVector(InX, InY, 100000.0), FVector(InX, InY, -100000.0), Static, Params)
				? Top.ImpactPoint.Z : Z;
			UE_LOG(LogBrokenSky, Display, TEXT("Save: the saved place (%.0f, %.0f, %.0f) lies beyond the world's edge: %s is brought inside, to (%.0f, %.0f, %.0f)"),
				X, Y, Z, *Name, InX, InY, InZ);
			X = InX;
			Y = InY;
			Z = InZ;
			Ground = FVector(X, Y, Z);
		}
	}
	// A place he could never leave (4 Dec 2026, hud-001): inside the ground or under the world, or (below) inside
	// rock with no open ground near. He is put at the village once every section is read, so that the villages he has
	// found are his own (UBSReturnSubsystem::PutAtVillage, from Apply). One in a known trap stands there first (below).
	const UBSReturnSubsystem* Return = UBSReturnSubsystem::Get(World);
	FString Village;
	if (Return)
	{
		FHitResult Top;
		if (!World->LineTraceSingleByObjectType(Top, FVector(X, Y, 100000.0), FVector(X, Y, -100000.0), Static, Params))
		{
			Village = TEXT("there is no ground at all at its x and y (outside the world)");
		}
		else if (Top.ImpactPoint.Z - Z >= UBSReturnSettings::Get()->UnderGroundDepth
			&& !World->LineTraceSingleByObjectType(Hit, FVector(X, Y, Z), FVector(X, Y, -200000.0), Static, Params))
		{
			Village = FString::Printf(TEXT("it lies %.1f m under the ground there with nothing under it (inside the ground, under the world)"), (Top.ImpactPoint.Z - Z) / 100.0);
		}
	}
	if (!Village.IsEmpty())
	{
		Out.bVillage = true;
		Out.From = FVector(X, Y, Z);
		Out.Why = Village;
		UE_LOG(LogBrokenSky, Display, TEXT("Save: the saved place (%.0f, %.0f, %.0f) is no place to stand (%s): %s is put at the village"), X, Y, Z, *Village, *Name);
		return Out;
	}
	// What is under him near his own height (he may have stood under a roof, in a house or on a bridge): from his
	// chest down. The place must still be one to stand on: the world is built anew between builds, and a hero saved
	// where a tree, a roof or a wall stands now, or where the ground has moved, is put on the nearest free ground.
	FString Why;
	// anim-001: saved in water (swimming, or wading where the bed is a water's): he starts on the nearest shore, the
	// nearest open ground that is no water's bed; with none within 48 m he swims where he was. In it: his feet (the
	// saved place) under the water's surface there. One saved on a bridge over a river stands over it, and stays.
	const UBSMoveSubsystem* SavedWaters = UBSMoveSubsystem::Get(World);
	FBSWaterSample SavedWater;
	const bool bUnderSurface = SavedWaters && SavedWaters->WaterAt(FVector(X, Y, Z), SavedWater) && SavedWater.bWater && Z < SavedWater.SurfaceZ - 10.0;
	const float SavedDepth = bUnderSurface ? SavedWaters->DepthAt(FVector(X, Y, Z)) : 0.f;
	const bool bSavedInWater = SavedDepth > 20.f;
	if (bSavedInWater)
	{
		Ground = FVector(X, Y, Z);
		Why = FString::Printf(TEXT("it is in water, %.1f m deep"), SavedDepth / 100.0);
	}
	else if (World->LineTraceSingleByObjectType(Hit, FVector(X, Y, Z + 120.0), FVector(X, Y, Z - 1000.0), Static, Params))
	{
		Ground = Hit.ImpactPoint;
		const UPrimitiveComponent* Under = Hit.GetComponent();
		if (FMath::Abs(Hit.ImpactPoint.Z - Z) > 300.0)
		{
			Why = FString::Printf(TEXT("the ground there is %.1f m lower now"), (Z - Hit.ImpactPoint.Z) / 100.0);
		}
		else if (Under && Under->GetClass()->GetName().Contains(TEXT("Foliage")))
		{
			Why = TEXT("a tree or a bush stands there");
		}
		else if (Hit.ImpactNormal.Z < 0.7f)
		{
			Why = TEXT("it is too steep to stand on");
		}
		else if (!UBSSaveSubsystem::HasRoomAt(World, Hero, Ground, HalfHeight, Radius, Under))
		{
			Why = TEXT("something stands there now");
		}
		else if (Under && !Under->GetClass()->GetName().StartsWith(TEXT("Landscape")))
		{
			// He stands on something built. A floor, a bridge, a wall's walk or a stair is a place to stand; the top
			// of a roof or of a gate is not (the Valley Gate's roof is where new heroes were put before 20 Nov 2026).
			// It is taken for such a top when it is the first thing under the sky there, the land lies a storey or
			// two under it (2.5 to 9 m), a person has room to stand on that land, and no water runs there (a
			// bridge has water or a gorge under it, a wall is solid under its walk).
			FHitResult Sky;
			FVector Land = FVector::ZeroVector;
			bool bLand = false;
			bool bOpenLand = false;
			const bool bTopmost = World->LineTraceSingleByObjectType(Sky, FVector(X, Y, 100000.0), FVector(X, Y, Ground.Z - 50.0), Static, Params)
				&& FMath::Abs(Sky.ImpactPoint.Z - Ground.Z) < 30.0;
			if (bTopmost && UBSSaveSubsystem::FindLandAt(World, Hero, FVector2D(X, Y), HalfHeight, Radius, Land, bLand, bOpenLand) && bLand)
			{
				const double Over = Ground.Z - Land.Z;
				const UBSMoveSubsystem* Waters = UBSMoveSubsystem::Get(World);
				if (Over > 250.0 && Over < 900.0 && !(Waters && Waters->DepthAt(Land) > 20.f) && UBSSaveSubsystem::HasRoomAt(World, Hero, Land, HalfHeight, Radius))
				{
					Why = FString::Printf(TEXT("it is the top of a roof or a gate, %.1f m over ground a person walks on"), Over / 100.0);
				}
			}
		}
	}
	else
	{
		Why = TEXT("there is no ground under it now");
	}
	if (!Why.IsEmpty())
	{
		FVector Free = FVector::ZeroVector;
		float Away = 0.f;
		bool bOpen = false;
		if (UBSSaveSubsystem::FindOpenGroundNear(World, Hero, FVector2D(X, Y), HalfHeight, Radius, 4800.f, Free, Away, bOpen) && bOpen)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Save: the saved place (%.0f, %.0f, %.0f) can no longer be stood on (%s): %s is put on free ground %.1f m from it, at (%.0f, %.0f, %.0f)"),
				X, Y, Z, *Why, *Name, Away / 100.f, Free.X, Free.Y, Free.Z);
			Ground = Free;
		}
		else if (bSavedInWater)
		{
			// Far out in a lake: he swims where he was (the water lifts him to its surface).
			UE_LOG(LogBrokenSky, Display, TEXT("Save: the saved place (%.0f, %.0f, %.0f) %s and no shore was found within 48 m: %s swims where he was"),
				X, Y, Z, *Why, *Name);
		}
		else if (Return)
		{
			// No open ground near (inside rock, a wall, a crowd of trees): the village, not the top surface, where he
			// could stand on a roof or a rock he cannot climb down from.
			Out.bVillage = true;
			Out.From = FVector(X, Y, Z);
			Out.Why = FString::Printf(TEXT("it can no longer be stood on (%s) and no open ground was found within 48 m"), *Why);
			UE_LOG(LogBrokenSky, Display, TEXT("Save: the saved place (%.0f, %.0f, %.0f) %s: %s is put at the village"), X, Y, Z, *Out.Why, *Name);
			return Out;
		}
		else
		{
			// No open ground near: the first thing under the sky there, as it always was.
			if (World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 100000.0), FVector(X, Y, -100000.0), Static, Params))
			{
				Ground = Hit.ImpactPoint;
			}
			UE_LOG(LogBrokenSky, Warning, TEXT("Save: the saved place (%.0f, %.0f, %.0f) can no longer be stood on (%s) and no free ground was found within 48 m: %s is put on the top surface there, at z=%.0f"),
				X, Y, Z, *Why, *Name, Ground.Z);
		}
	}
	if (const FBSReturnTrap* Trap = Return ? Return->FindTrap(Ground) : nullptr)
	{
		// He is put where he was saved and, a few seconds after the loading screen, at the village: unless a quest
		// brings him out first (the glide home sets a hero who is down in the rift back on the Leap by itself, and
		// putting him in Dawnglade instead could count his landing on the green).
		Out.bTrap = true;
		Out.Why = FString::Printf(TEXT("he was loaded in a known trap, %s (%s)"), *Trap->Name, *Trap->Id.ToString());
		UE_LOG(LogBrokenSky, Display, TEXT("Save: the saved place (%.0f, %.0f, %.0f): %s: he stands there, and is put at the village soon unless a quest brings him out"),
			X, Y, Z, *Out.Why);
	}
	return Out;
}

void FBSSavePlace::Stand(ACharacter* Hero, const FVector& Ground, float Yaw)
{
	const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FRotator Facing(0.0, Yaw, 0.0);
	// The hero turns to the facing it is told (FacingYaw): tell it, or it turns back to where the level started it.
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->SetActorLocationAndRotation(Ground + FVector(0.0, 0.0, HalfHeight + 3.f), Facing, false, nullptr, ETeleportType::TeleportPhysics);
	Hero->GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* Controller = Cast<APlayerController>(Hero->GetController()))
	{
		Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.0));
	}
}
