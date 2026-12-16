#include "BSMoveCheats.h"
#include "BSAIPlayerSubsystem.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSMoveSubsystem.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	void AddMoveCheatsTo(UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSMoveCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSMoveCheats>(Manager));
		}
	}
}

void UBSMoveCheats::RegisterWithCheatManagers(UWorld* World)
{
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = true;
		UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			AddMoveCheatsTo(Manager);
		}));
	}
	if (World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* Controller = It->Get())
			{
				AddMoveCheatsTo(Controller->CheatManager);
			}
		}
	}
}

ACharacter* UBSMoveCheats::GetHero(const TCHAR* Command) const
{
	const APlayerController* Controller = GetPlayerController();
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: the player has no hero"), Command);
	}
	return Hero;
}

UBSGlideComponent* UBSMoveCheats::GetGlide(const TCHAR* Command) const
{
	ACharacter* Hero = GetHero(Command);
	return Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
}

void UBSMoveCheats::BSGlideGrant(int32 Has)
{
	if (UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideGrant")))
	{
		Glide->SetHasGlider(Has != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSGlideGrant %d: %s"), Has, *Glide->Describe());
	}
}

void UBSMoveCheats::BSGlideBegin()
{
	UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideBegin"));
	if (!Glide)
	{
		return;
	}
	FString Why;
	if (Glide->BeginGlide(&Why))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGlideBegin: the wing is open | %s"), *Glide->Describe());
	}
	else if (Why == TEXT("he is not in the air") && Glide->Launch())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGlideBegin: he is on the ground: a running jump, the wing opens when he is high enough over what is under him"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGlideBegin: refused, %s | %s"), *Why, *Glide->Describe());
	}
}

void UBSMoveCheats::BSGlideEnd()
{
	if (UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideEnd")))
	{
		Glide->EndGlide();
	}
}

void UBSMoveCheats::BSGlideTo(float X, float Y, float Z)
{
	if (UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideTo")))
	{
		if (Glide->SteerTo(FVector(X, Y, Z)))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSGlideTo x=%.0f y=%.0f z=%.0f | %s"), X, Y, Z, *Glide->Describe());
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSGlideTo: refused, he does not glide and no launch waits | %s"), *Glide->Describe());
		}
	}
}

void UBSMoveCheats::BSGlideHome()
{
	ACharacter* Hero = GetHero(TEXT("BSGlideHome"));
	if (!Hero)
	{
		return;
	}
	const UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(this);
	const TArray<FVector>* Path = Crowd ? &Crowd->GetGraph().GlidePath : nullptr;
	if (!Path || Path->Num() < 2)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGlideHome: this level has no glide path (the AI players' routes have none)"));
		return;
	}
	// The points that still lie ahead: from the one after the nearest on.
	const FVector Now = Hero->GetActorLocation();
	int32 Nearest = 0;
	for (int32 Index = 1; Index < Path->Num(); ++Index)
	{
		if (FVector::DistSquared2D((*Path)[Index], Now) < FVector::DistSquared2D((*Path)[Nearest], Now))
		{
			Nearest = Index;
		}
	}
	TArray<FVector> Points;
	for (int32 Index = FMath::Min(Nearest + 1, Path->Num() - 1); Index < Path->Num(); ++Index)
	{
		Points.Add((*Path)[Index]);
	}
	// Come down on the ground that is really there at the end, if it can be found from here.
	FHitResult Hit;
	FVector& Last = Points.Last();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSGlideHome), false, Hero);
	const bool bGround = GetWorld()->LineTraceSingleByChannel(Hit, FVector(Last.X, Last.Y, 100000.0), FVector(Last.X, Last.Y, -100000.0), ECC_Pawn, Params);
	if (bGround)
	{
		Last.Z = Hit.ImpactPoint.Z;
	}
	if (!Hero->FindComponentByClass<UBSGlideComponent>()->SteerAlong(Points))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGlideHome: refused, he does not glide and no launch waits | %s"), *Hero->FindComponentByClass<UBSGlideComponent>()->Describe());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSGlideHome: %d points ahead, the landing at x=%.0f y=%.0f z=%.0f (%s) | %s"), Points.Num(), Last.X, Last.Y, Last.Z,
		bGround ? TEXT("the ground found there") : TEXT("the path's own height: no ground found there"), *Hero->FindComponentByClass<UBSGlideComponent>()->Describe());
}

void UBSMoveCheats::BSGlideStop()
{
	if (UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideStop")))
	{
		Glide->StopSteering();
	}
}

void UBSMoveCheats::BSGlideStatus()
{
	if (const UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideStatus")))
	{
		const ACharacter* Hero = GetHero(TEXT("BSGlideStatus"));
		FString PlaceName;
		const UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
		const FName Place = World ? World->PlaceAt(Hero->GetActorLocation(), &PlaceName) : FName();
		UE_LOG(LogBrokenSky, Display, TEXT("BSGlideStatus %s | place=%s | world: %d begun, %d ended, %d landed"), *Glide->Describe(),
			Place.IsNone() ? TEXT("none") : *FString::Printf(TEXT("%s (%s)"), *Place.ToString(), *PlaceName),
			World ? World->GlidesBegun : 0, World ? World->GlidesEnded : 0, World ? World->GlidesLanded : 0);
	}
}

void UBSMoveCheats::BSGlideLog(int32 On)
{
	if (UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideLog")))
	{
		Glide->bLogFlight = On != 0;
	}
}

void UBSMoveCheats::BSGlideExpect(const FString& What, const FString& Value)
{
	const UBSGlideComponent* Glide = GetGlide(TEXT("BSGlideExpect"));
	if (!Glide)
	{
		return;
	}
	const FBSGlideReport& Last = Glide->GetLastReport();
	bool bYes = false;
	FString Is;
	if (What == TEXT("gliding"))
	{
		bYes = Glide->IsGliding() == (FCString::Atoi(*Value) != 0);
		Is = Glide->IsGliding() ? TEXT("he glides") : TEXT("he does not glide");
	}
	else if (What == TEXT("has"))
	{
		bYes = Glide->HasGlider() == (FCString::Atoi(*Value) != 0);
		Is = Glide->HasGlider() ? TEXT("he has a glider") : TEXT("he has no glider");
	}
	else if (What == TEXT("ended"))
	{
		bYes = !Glide->IsGliding() && Value == UBSGlideComponent::EndWord(Last.Reason);
		Is = Glide->IsGliding() ? FString(TEXT("he still glides")) : FString::Printf(TEXT("the last glide ended: %s"), UBSGlideComponent::EndWord(Last.Reason));
	}
	else if (What == TEXT("landed_in"))
	{
		bYes = !Glide->IsGliding() && Last.Reason == EBSGlideEnd::Landed && Last.EndPlace == FName(*Value.ToLower());
		Is = Glide->IsGliding() ? FString(TEXT("he still glides"))
			: FString::Printf(TEXT("the last glide ended: %s, in %s"), UBSGlideComponent::EndWord(Last.Reason), Last.EndPlace.IsNone() ? TEXT("no place") : *Last.EndPlace.ToString());
	}
	else if (What == TEXT("landed_near"))
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() == 3)
		{
			const double Distance = FVector::Dist2D(Last.EndLocation, FVector(FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]), 0.0)) / 100.0;
			bYes = !Glide->IsGliding() && Last.Reason == EBSGlideEnd::Landed && Distance <= FCString::Atod(*Parts[0]);
			Is = Glide->IsGliding() ? FString(TEXT("he still glides")) : FString::Printf(TEXT("the last glide ended: %s, %.0f m from the point"), UBSGlideComponent::EndWord(Last.Reason), Distance);
		}
		else
		{
			Is = TEXT("want <metres>,<x>,<y>");
		}
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGlideExpect: no check called '%s' (gliding, has, ended, landed_in, landed_near)"), *What);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGlideExpect %s %s: yes (%s)"), *What, *Value, *Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGlideExpect %s %s: NO, %s"), *What, *Value, *Is);
	}
}

// ------------------------------------------------------------------ swimming

UBSSwimComponent* UBSMoveCheats::GetSwim(const TCHAR* Command) const
{
	ACharacter* Hero = GetHero(Command);
	return Hero ? Hero->FindComponentByClass<UBSSwimComponent>() : nullptr;
}

namespace
{
	/**
	 * The floor of a test level under a point: whatever stands still there, looked for from far above (200 m). Where that
	 * finds nothing the ground may stand higher than 200 m (the zone's northern mountains: light-009's pool at the north
	 * wall), so it looks once more from 2 km up.
	 */
	bool FindMoveTestFloor(const UWorld* World, double X, double Y, double& OutZ)
	{
		FHitResult Hit;
		if (World && (World->LineTraceSingleByChannel(Hit, FVector(X, Y, 20000.0), FVector(X, Y, -20000.0), ECC_WorldStatic)
			|| World->LineTraceSingleByChannel(Hit, FVector(X, Y, 200000.0), FVector(X, Y, 20000.0), ECC_WorldStatic)))
		{
			OutZ = Hit.ImpactPoint.Z;
			return true;
		}
		return false;
	}
}

void UBSMoveCheats::BSSwimPool(float X, float Y, float Radius, float Depth)
{
	UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	double Floor = 0.0;
	if (!World || !FindMoveTestFloor(GetWorld(), X, Y, Floor))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwimPool: no floor under x=%.0f y=%.0f"), X, Y);
		return;
	}
	World->AddTestPool(FVector(X, Y, 0.0), Radius, static_cast<float>(Floor) + Depth);
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwimPool: a pool at x=%.0f y=%.0f, %.0f m across, %.0f cm over the floor at z=%.0f | %s"), X, Y, Radius / 50.f, Depth, Floor, *World->DescribeWaters());
}

void UBSMoveCheats::BSSwimStream(float X0, float Y0, float X1, float Y1, float HalfWidth, float Depth, float Current, int32 Lip)
{
	UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	double Floor = 0.0;
	if (!World || !FindMoveTestFloor(GetWorld(), X0, Y0, Floor))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwimStream: no floor under x=%.0f y=%.0f"), X0, Y0);
		return;
	}
	World->AddTestStream(FVector(X0, Y0, 0.0), FVector(X1, Y1, 0.0), HalfWidth, static_cast<float>(Floor) + Depth, Current, Lip != 0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwimStream: from x=%.0f y=%.0f to x=%.0f y=%.0f, %.0f m wide, %.0f cm over the floor, %.0f cm/s%s | %s"), X0, Y0, X1, Y1, HalfWidth / 50.f, Depth, Current,
		Lip != 0 ? TEXT(", a lip at its end") : TEXT(""), *World->DescribeWaters());
}

void UBSMoveCheats::BSSwimRamp(float X, float Y, float Yaw, float TopHeight, float Slope, float Width)
{
	UWorld* World = GetWorld();
	double Floor = 0.0;
	if (!FindMoveTestFloor(World, X, Y, Floor))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwimRamp: no floor under x=%.0f y=%.0f"), X, Y);
		return;
	}
	// A slab 20 cm thick whose upper face runs from the top end down to a little under the floor.
	const float Angle = FMath::Clamp(Slope, 2.f, 60.f);
	const float Length = (TopHeight + 30.f) / FMath::Sin(FMath::DegreesToRadians(Angle));
	const FRotator Turn(-Angle, Yaw, 0.f);
	const FVector Top(X, Y, Floor + TopHeight);
	const FVector Middle = Top + Turn.RotateVector(FVector(0.5 * Length, 0.0, -10.0));
	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Middle, Turn);
	if (!Actor)
	{
		return;
	}
	UStaticMeshComponent* Shape = Actor->GetStaticMeshComponent();
	Shape->SetMobility(EComponentMobility::Movable);
	Shape->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Shape->SetCollisionProfileName(TEXT("BlockAll"));
	Actor->SetActorScale3D(FVector(Length / 100.f, Width / 100.f, 0.2f));
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (UMaterialInstanceDynamic* Material = Plain ? UMaterialInstanceDynamic::Create(Plain, Actor) : nullptr)
	{
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.33f, 0.27f, 0.2f));
		Shape->SetMaterial(0, Material);
	}
	const FVector Foot = Top + Turn.RotateVector(FVector(TopHeight / FMath::Sin(FMath::DegreesToRadians(Angle)), 0.0, 0.0));
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwimRamp: from x=%.0f y=%.0f z=%.0f down at %.0f degrees to the floor at x=%.0f y=%.0f, %.1f m long, %.1f m wide"),
		Top.X, Top.Y, Top.Z, Angle, Foot.X, Foot.Y, Length / 100.f, Width / 100.f);
}

void UBSMoveCheats::BSSwimClear()
{
	if (UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this))
	{
		World->ClearTestWaters();
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwimClear: %s"), *World->DescribeWaters());
	}
}

void UBSMoveCheats::BSSwimStatus()
{
	if (const UBSSwimComponent* Swim = GetSwim(TEXT("BSSwimStatus")))
	{
		const UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwimStatus %s | world: %d went afloat, %d swims ended, %d splashes in"), *Swim->Describe(),
			World ? World->SwimsBegun : 0, World ? World->SwimsEnded : 0, World ? World->WaterEntries : 0);
	}
}

void UBSMoveCheats::BSSwimLog(int32 On)
{
	if (UBSSwimComponent* Swim = GetSwim(TEXT("BSSwimLog")))
	{
		Swim->bLogSwim = On != 0;
		if (UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this))
		{
			World->bLogAllWater = On >= 2;
		}
	}
}

void UBSMoveCheats::BSSwimWater(float X, float Y)
{
	const UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	if (!World)
	{
		return;
	}
	if (X == 0.f && Y == 0.f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwimWater: %s"), *World->DescribeWaters());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwimWater %s"), *World->DescribeWaterAt(FVector(X, Y, 0.0)));
}

void UBSMoveCheats::BSSwimDeepBetween(float X0, float Y0, float X1, float Y1)
{
	if (const UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwimDeepBetween x=%.0f y=%.0f and x=%.0f y=%.0f: %s"), X0, Y0, X1, Y1,
			World->IsDeepBetween(FVector(X0, Y0, 0.0), FVector(X1, Y1, 0.0)) ? TEXT("deep water on the way") : TEXT("no deep water on the way"));
	}
}

void UBSMoveCheats::BSSwimExpect(const FString& What, const FString& Value)
{
	const ACharacter* Hero = GetHero(TEXT("BSSwimExpect"));
	const UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	if (!Hero || !World)
	{
		return;
	}
	const UBSSwimComponent* Swim = Hero->FindComponentByClass<UBSSwimComponent>();
	const float Number = FCString::Atof(*Value);
	const bool bFlag = FCString::Atoi(*Value) != 0;
	const float Speed = static_cast<float>(Hero->GetVelocity().Size2D());
	bool bYes = false;
	FString Is;
	auto Point = [&Value](FVector& Out)
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() != 2)
		{
			return false;
		}
		Out = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), 0.0);
		return true;
	};
	if (What == TEXT("swimming"))
	{
		bYes = Swim->IsSwimming() == bFlag;
		Is = Swim->IsSwimming() ? TEXT("he swims") : TEXT("he does not swim");
	}
	else if (What == TEXT("wading"))
	{
		bYes = Swim->IsWading() == bFlag;
		Is = FString::Printf(TEXT("%s, %.0f cm of water at his feet"), Swim->IsWading() ? TEXT("he wades") : TEXT("he does not wade"), Swim->GetWaterDepth());
	}
	else if (What == TEXT("in_water"))
	{
		bYes = Swim->IsInWater() == bFlag;
		Is = FString::Printf(TEXT("%.0f cm of water at his feet"), Swim->GetWaterDepth());
	}
	else if (What == TEXT("depth_over") || What == TEXT("depth_under"))
	{
		bYes = What == TEXT("depth_over") ? Swim->GetWaterDepth() >= Number : Swim->GetWaterDepth() <= Number;
		Is = FString::Printf(TEXT("%.0f cm of water at his feet"), Swim->GetWaterDepth());
	}
	else if (What == TEXT("entry"))
	{
		bYes = Value == UBSSwimComponent::EntryWord(Swim->GetEntry());
		Is = FString::Printf(TEXT("he went afloat last: %s"), UBSSwimComponent::EntryWord(Swim->GetEntry()));
	}
	else if (What == TEXT("ended"))
	{
		bYes = !Swim->IsSwimming() && Value == UBSSwimComponent::EndWord(Swim->GetLastEnd());
		Is = Swim->IsSwimming() ? FString(TEXT("he still swims")) : FString::Printf(TEXT("the last swim ended: %s"), UBSSwimComponent::EndWord(Swim->GetLastEnd()));
	}
	else if (What == TEXT("held"))
	{
		bYes = Swim->IsHeldAtLip() == bFlag;
		Is = FString::Printf(TEXT("%s, %.1f m above the lip"), Swim->IsHeldAtLip() ? TEXT("the water holds him") : TEXT("nothing holds him"), Swim->GetDistanceToLip() / 100.f);
	}
	else if (What == TEXT("lip_under") || What == TEXT("lip_over"))
	{
		const float Lip = Swim->GetDistanceToLip() / 100.f;
		bYes = Swim->GetDistanceToLip() >= 0.f && (What == TEXT("lip_under") ? Lip <= Number : Lip >= Number);
		Is = Swim->GetDistanceToLip() >= 0.f ? FString::Printf(TEXT("%.1f m above the lip"), Lip) : FString(TEXT("no lip in this water, or no water here"));
	}
	else if (What == TEXT("mounted"))
	{
		bYes = Hero->FindComponentByClass<UBSMountComponent>()->HasMount() == bFlag;
		Is = Hero->FindComponentByClass<UBSMountComponent>()->HasMount() ? TEXT("he is on a mount") : TEXT("he is on no mount");
	}
	else if (What == TEXT("line_near"))
	{
		bYes = FMath::Abs(Swim->GetSwimLine() - Number) <= 3.f;
		Is = FString::Printf(TEXT("his swim line is %.1f cm"), Swim->GetSwimLine());
	}
	else if (What == TEXT("speed_near") || What == TEXT("speed_under"))
	{
		bYes = What == TEXT("speed_near") ? FMath::Abs(Speed - Number) <= 30.f : Speed <= Number;
		Is = FString::Printf(TEXT("%.0f cm/s over the ground"), Speed);
	}
	else if (What == TEXT("camera_over"))
	{
		const FVector Camera = Hero->FindComponentByClass<UCameraComponent>()->GetComponentLocation();
		FBSWaterSample At;
		double Ground = 0.0;
		const bool bOverWater = World->WaterAt(Camera, At) && World->GroundUnder(Camera.X, Camera.Y, At.SurfaceZ + 2.0, 600.0, Ground);
		bYes = !bOverWater || Camera.Z - At.SurfaceZ >= Number;
		Is = bOverWater ? FString::Printf(TEXT("the camera is %.0f cm over the water, the look is held at %.1f degrees"), Camera.Z - At.SurfaceZ, Swim->GetCameraPitchLimit())
			: FString(TEXT("the camera is not over water"));
	}
	else if (What == TEXT("deep_at") || What == TEXT("dry_at"))
	{
		FVector At;
		if (Point(At))
		{
			const float Depth = World->DepthAt(At);
			bYes = What == TEXT("deep_at") ? Depth >= 100.f : Depth <= 0.f;
			Is = FString::Printf(TEXT("%.0f cm of water there"), Depth);
		}
		else
		{
			Is = TEXT("want <x>,<y>");
		}
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwimExpect: no check called '%s'"), *What);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwimExpect %s %s: yes (%s)"), *What, *Value, *Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwimExpect %s %s: NO, %s"), *What, *Value, *Is);
	}
}
