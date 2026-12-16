// lap-001 (5 Dec 2026): test commands for the practice lap's loop round the Barley Field. A route over open ground is
// looked at before gates stand on it (BSQuestRouteSurvey), and the faint gate after the next one is checked
// (BSQuestExpectGateAfter). First Wind's landing on Fledgling Green: a glide flown along a path (BSQuestGlideAlong), and a fall with no wing (BSQuestDropAt, firstwind-001). The rest of the quests' test commands are in BSQuestCheats.cpp.

#include "BSQuestCheats.h"
#include "BrokenSky.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMoveSubsystem.h"
#include "BSNpcSubsystem.h"
#include "BSQuestGate.h"
#include "BSQuestObject.h"
#include "BSQuestSubsystem.h"
#include "BSUISubsystem.h"
#include "BSWaterTypes.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UBSQuestCheats::BSQuestRouteSurvey(const FString& Points, int32 Loop, float StepCm, float ClearCm)
{
	UWorld* World = GetWorld();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	if (!World || !People || !Move)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestRouteSurvey: NO, no world, people or movement here"));
		return;
	}
	TArray<FVector2D> Design;
	TArray<FString> Words;
	Points.ParseIntoArrayWS(Words);
	for (const FString& Word : Words)
	{
		FString X;
		FString Y;
		if (Word.StartsWith(TEXT("@")))
		{
			// "@ob_ride_post": every point of that thing as the game has loaded it, in its order, each where a rider
			// passes it (its "pass_cm", or the point itself). A gate moved in the data is surveyed where it now stands.
			const UBSQuestSubsystem* Quests = GetQuests();
			const FBSQuestObjectSpec* Object = Quests ? Quests->GetData().Objects.Find(FName(*Word.RightChop(1))) : nullptr;
			if (!Object || Object->Points.Num() == 0)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSQuestRouteSurvey: NO, the data has no thing '%s' with points"), *Word.RightChop(1));
				return;
			}
			for (int32 Point = 0; Point < Object->Points.Num(); ++Point)
			{
				Design.Add(Object->Passes.IsValidIndex(Point) && Object->Passes[Point].IsSet() ? Object->Passes[Point].GetValue() : Object->Points[Point]);
			}
		}
		else if (Word.Split(TEXT(","), &X, &Y))
		{
			Design.Add(FVector2D(FCString::Atod(*X), FCString::Atod(*Y)));
		}
	}
	if (Design.Num() < 2)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestRouteSurvey: NO, give two points or more as \"x,y x,y\" (got '%s')"), *Points);
		return;
	}
	const double Step = FMath::Max(50.0, static_cast<double>(StepCm));
	const double Clear = FMath::Max(100.0, static_cast<double>(ClearCm));
	const APlayerController* Controller = World->GetFirstPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	FCollisionQueryParams Params(TEXT("BSQuestRouteSurvey"), false);
	if (Hero)
	{
		Params.AddIgnoredActor(Hero);
	}
	// A mount's body: a capsule as wide as a horse and about as high as its back, swept a metre over the ground.
	const FCollisionShape Body = FCollisionShape::MakeCapsule(70.f, 110.f);
	auto GroundZ = [Move](const FVector2D& Level, double& OutZ)
	{
		return Move->GroundUnder(Level.X, Level.Y, 200000.0, 400000.0, OutZ);
	};
	TArray<FString> Faults;

	// The points: ground, slope, water, and what stands near.
	for (int32 Index = 0; Index < Design.Num(); ++Index)
	{
		const FVector2D Level = People->DesignToLevel(Design[Index]);
		double Z = 0.0;
		if (!GroundZ(Level, Z))
		{
			Faults.Add(FString::Printf(TEXT("point %d: no ground found"), Index + 1));
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestRouteSurvey   point %d (%.0f, %.0f): NO ground found"), Index + 1, Design[Index].X, Design[Index].Y);
			continue;
		}
		// The slope: the ground 3 m to each side, the steepest of the two ways.
		double Slope = 0.0;
		for (const FVector2D& Side : { FVector2D(300.0, 0.0), FVector2D(0.0, 300.0) })
		{
			double A = 0.0;
			double B = 0.0;
			if (GroundZ(Level + Side, A) && GroundZ(Level - Side, B))
			{
				Slope = FMath::Max(Slope, FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(A - B) / 600.0)));
			}
		}
		FBSWaterSample Water;
		const bool bWater = Move->WaterAt(FVector(Level.X, Level.Y, Z), Water);
		const float Depth = Move->DepthAt(FVector(Level.X, Level.Y, Z));
		// What stands within Clear of it: a capsule that wide about the point, which also reaches Clear under the ground
		// and Clear and four metres over it, so a bough that hangs over the gate is named too.
		TArray<FOverlapResult> Near;
		World->OverlapMultiByChannel(Near, FVector(Level.X, Level.Y, Z + 200.0), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(static_cast<float>(Clear), 200.f + static_cast<float>(Clear)), Params);
		TArray<FString> Standing;
		for (const FOverlapResult& One : Near)
		{
			const UPrimitiveComponent* Part = One.GetComponent();
			const AActor* Actor = One.GetActor();
			if (!Part || !Actor || Part->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block || Actor->IsA<APawn>())
			{
				continue;
			}
			// The ground itself is not in the way.
			if (Part->GetClass()->GetName().Contains(TEXT("Landscape")))
			{
				continue;
			}
			FVector Nearest;
			const float Apart = Part->GetDistanceToCollision(FVector(Level.X, Level.Y, Z + 100.0), Nearest);
			FString Name = Actor->GetName();
#if WITH_EDITOR
			Name = Actor->GetActorLabel();
#endif
			Standing.Add(FString::Printf(TEXT("%s.%s %.0f cm"), *Name, *Part->GetName(), Apart));
		}
		const bool bSteep = Slope > 12.0;
		const bool bWet = bWater && Depth > 20.f;
		if (bSteep || bWet || Standing.Num() > 0)
		{
			Faults.Add(FString::Printf(TEXT("point %d:%s%s%s"), Index + 1, bSteep ? TEXT(" steep") : TEXT(""), bWet ? TEXT(" water") : TEXT(""), Standing.Num() > 0 ? *(TEXT(" ") + Standing[0]) : TEXT("")));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestRouteSurvey   point %d (%.0f, %.0f): ground z=%.0f, slope %.1f deg, water %s, within %.0f m: %s"), Index + 1, Design[Index].X, Design[Index].Y, Z, Slope,
			bWater ? *FString::Printf(TEXT("%.0f cm deep (%s)"), Depth, *Water.Water.ToString()) : TEXT("none"), Clear / 100.0, Standing.Num() > 0 ? *FString::Join(Standing, TEXT("; ")) : TEXT("nothing that blocks"));
	}

	// The legs: every Step along the straight line, the ground's rise and what a rider would run into.
	const int32 Legs = Design.Num() - (Loop != 0 ? 0 : 1);
	double Total = 0.0;
	for (int32 Leg = 0; Leg < Legs; ++Leg)
	{
		const FVector2D A = Design[Leg];
		const FVector2D B = Design[(Leg + 1) % Design.Num()];
		const double Length = FVector2D::Distance(A, B);
		Total += Length;
		const int32 Samples = FMath::Max(1, FMath::CeilToInt(Length / Step));
		double SteepestSlope = 0.0;
		double SteepestAt = 0.0;
		double Lowest = UE_BIG_NUMBER;
		double Highest = -UE_BIG_NUMBER;
		double WetFrom = -1.0;
		double WetDeepest = 0.0;
		TArray<FString> Hits;
		TSet<FString> HitNames;
		FVector Last = FVector::ZeroVector;
		bool bHasLast = false;
		for (int32 Sample = 0; Sample <= Samples; ++Sample)
		{
			const double Share = static_cast<double>(Sample) / Samples;
			const FVector2D Level = People->DesignToLevel(FMath::Lerp(A, B, Share));
			double Z = 0.0;
			if (!GroundZ(Level, Z))
			{
				Hits.Add(FString::Printf(TEXT("no ground at %.0f m"), Share * Length / 100.0));
				continue;
			}
			Lowest = FMath::Min(Lowest, Z);
			Highest = FMath::Max(Highest, Z);
			const FVector Here(Level.X, Level.Y, Z);
			const float Depth = Move->DepthAt(Here);
			if (Depth > 20.f)
			{
				WetFrom = WetFrom < 0.0 ? Share * Length / 100.0 : WetFrom;
				WetDeepest = FMath::Max(WetDeepest, static_cast<double>(Depth));
			}
			if (bHasLast)
			{
				const double Run = FVector2D::Distance(FVector2D(Here), FVector2D(Last));
				const double Slope = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Here.Z - Last.Z) / FMath::Max(Run, 1.0)));
				if (Slope > SteepestSlope)
				{
					SteepestSlope = Slope;
					SteepestAt = Share * Length / 100.0;
				}
				// Everything a mount's body touches between the two samples: a box as wide and high as the body along the
				// piece of the line, a little over the ground. (A sweep stops at the first thing that blocks it: where
				// that was the ground's own rise it was passed over, and a fence just behind it was never seen.)
				const FVector Lift(0.0, 0.0, 130.0);
				const FVector Along = Here - Last;
				TArray<FOverlapResult> Touched;
				World->OverlapMultiByChannel(Touched, (Last + Here) * 0.5 + Lift, FRotationMatrix::MakeFromX(Along).ToQuat(), ECC_Pawn,
					FCollisionShape::MakeBox(FVector(Along.Size() * 0.5 + Body.GetCapsuleRadius(), Body.GetCapsuleRadius(), Body.GetCapsuleHalfHeight())), Params);
				for (const FOverlapResult& One : Touched)
				{
					const UPrimitiveComponent* Part = One.GetComponent();
					const AActor* Actor = One.GetActor();
					if (!Part || !Actor || Part->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block || Part->GetClass()->GetName().Contains(TEXT("Landscape")) || Actor->IsA<APawn>())
					{
						continue;
					}
					FString Name = Actor->GetName();
#if WITH_EDITOR
					Name = Actor->GetActorLabel();
#endif
					Name += TEXT(".") + Part->GetName();
					if (!HitNames.Contains(Name))
					{
						HitNames.Add(Name);
						Hits.Add(FString::Printf(TEXT("%s at %.0f m (near x=%.0f y=%.0f)"), *Name, Share * Length / 100.0, Here.X, Here.Y));
					}
				}
			}
			Last = Here;
			bHasLast = true;
		}
		const bool bSteep = SteepestSlope > 25.0;
		if (bSteep || WetFrom >= 0.0 || Hits.Num() > 0)
		{
			Faults.Add(FString::Printf(TEXT("leg %d-%d:%s%s%s"), Leg + 1, (Leg + 1) % Design.Num() + 1, bSteep ? TEXT(" steep") : TEXT(""), WetFrom >= 0.0 ? TEXT(" water") : TEXT(""),
				Hits.Num() > 0 ? *(TEXT(" ") + Hits[0]) : TEXT("")));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestRouteSurvey   leg %d-%d: %.0f m; the ground from z=%.0f to %.0f, steepest %.1f deg at %.0f m; water %s; in the way: %s"), Leg + 1, (Leg + 1) % Design.Num() + 1,
			Length / 100.0, Lowest, Highest, SteepestSlope, SteepestAt, WetFrom >= 0.0 ? *FString::Printf(TEXT("from %.0f m, %.0f cm deep at most"), WetFrom, WetDeepest) : TEXT("none"),
			Hits.Num() > 0 ? *FString::Join(Hits, TEXT("; ")) : TEXT("nothing"));
	}
	if (Faults.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestRouteSurvey: CLEAR, %d points, %.0f m of legs: no steep ground, no water and nothing in a rider's way"), Design.Num(), Total / 100.0);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestRouteSurvey: BLOCKED, %d points, %.0f m of legs: %s"), Design.Num(), Total / 100.0, *FString::Join(Faults, TEXT(" | ")));
	}
}

void UBSQuestCheats::BSQuestExpectGateAfter(const FString& Object, int32 Point)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	FName At;
	int32 AtPoint = 0;
	bool bShown = false;
	FString What;
	const bool bStands = Quests->GetGateAfter(At, AtPoint, bShown, What);
	const bool bNone = Object == TEXT("none") || Point <= 0;
	// Every gate of light in the level must be one the quests still hold: the lit one, the faint one, and the ring of light
	// of each landing ring that stands. One more is a gate left behind (after a save was read, a quest given up or done).
	FName LitAt;
	int32 LitPoint = 0;
	bool bLitShown = false;
	FString LitWhat;
	int32 Held = (Quests->GetGate(LitAt, LitPoint, bLitShown, LitWhat) ? 1 : 0) + (bStands ? 1 : 0);
	int32 Rings = 0;
	for (const FBSQuestThing& Thing : Quests->GetThingRecords())
	{
		const ABSQuestObject* Body = Thing.Actor.Get();
		Rings += Body && Body->GetCompanion() && Body->GetCompanion()->IsA<ABSQuestGate>() ? 1 : 0;
	}
	int32 Live = 0;
	for (TActorIterator<ABSQuestGate> It(GetWorld()); It; ++It)
	{
		++Live;
	}
	const bool bNoneLeft = Live == Held + Rings;
	const bool bOk = (bNone ? !bStands : (bStands && bShown && At == FName(*Object) && AtPoint == Point - 1)) && bNoneLeft;
	const FString Is = (bStands ? FString::Printf(TEXT("at %s #%d: %s"), *At.ToString(), AtPoint + 1, *What) : FString(TEXT("no faint gate stands")))
		+ FString::Printf(TEXT("; %d gates and rings of light in the level, %d of them the quests' own (%d landing rings)%s"), Live, Held + Rings, Rings,
			bNoneLeft ? TEXT("") : TEXT(": ONE WAS LEFT BEHIND"));
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectGateAfter %s %d: yes, %s"), *Object, Point, *Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGateAfter %s %d: NO, %s"), *Object, Point, *Is);
	}
}

void UBSQuestCheats::BSQuestGlideAlong(const FString& Points, float Z)
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
	if (!Glide)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestGlideAlong: no hero with a wing"));
		return;
	}
	// The console gives a test's line word by word, so the points may be joined by "_" ("x,y_x,y") as well as by spaces.
	TArray<FString> Words;
	Points.Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(Words);
	TArray<FVector> Path;
	for (const FString& Word : Words)
	{
		FString Left, Right;
		if (Word.Split(TEXT(","), &Left, &Right))
		{
			Path.Add(FVector(FCString::Atod(*Left), FCString::Atod(*Right), Z));
		}
	}
	if (Path.Num() == 0 || !Glide->SteerAlong(Path))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestGlideAlong: refused (%d points); he does not glide and no launch waits | %s"), Path.Num(), *Glide->Describe());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGlideAlong: %d points, landing at z=%.0f | %s"), Path.Num(), Z, *Glide->Describe());
}

void UBSQuestCheats::BSQuestDropAt(float X, float Y, float Height)
{
	const APlayerController* Controller = GetPlayerController();
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestDropAt: the player has no hero"));
		return;
	}
	if (UBSGlideComponent* Glide = Hero->FindComponentByClass<UBSGlideComponent>(); Glide && Glide->IsGliding())
	{
		Glide->EndGlide();
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSQuestDropAt), false);
	Params.AddIgnoredActor(Hero);
	if (!World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 100000.0), FVector(X, Y, -100000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestDropAt: no ground at %.0f %.0f"), X, Y);
		return;
	}
	const FVector At = Hit.ImpactPoint + FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + FMath::Max(Height, 0.f));
	UCharacterMovementComponent* Movement = Hero->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Hero->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
	Movement->SetMovementMode(MOVE_Falling);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestDropAt: the hero falls from %.1f m over the ground at (%.0f %.0f), the ground at z=%.0f, his wing shut"), Height / 100.f, X, Y, Hit.ImpactPoint.Z);
}

void UBSQuestCheats::BSQuestExpectPlate(const FString& NamePart, int32 Shown)
{
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	if (!UI)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectPlate %s %d: NO, the interface is not up"), *NamePart, Shown);
		return;
	}
	const FString Words = NamePart.Replace(TEXT("_"), TEXT(" "));
	// "Shown" is any plate with these words that the interface holds for the picture and the world does not hide (a wall
	// between it and the camera). Its fading with distance and whether it is in the picture are the pictures' to show.
	const FBSUIPlate* Seen = nullptr;
	const FBSUIPlate* Any = nullptr;
	for (const FBSUIPlate& Plate : UI->GetModel().Plates)
	{
		if (Plate.Info.Name.Contains(Words, ESearchCase::IgnoreCase))
		{
			Any = Any ? Any : &Plate;
			if (!Plate.bHiddenByWorld)
			{
				Seen = &Plate;
				break;
			}
		}
	}
	const FBSUIPlate* Found = Seen ? Seen : Any;
	const FString Said = Found ? FString::Printf(TEXT("'%s' %.0f m from the hero, marker %s, %s"), *Found->Info.Name, Found->Distance / 100.f,
		Found->Info.Marker.IsNone() ? TEXT("none") : *Found->Info.Marker.ToString(), Found->bHiddenByWorld ? TEXT("hidden by the world") : TEXT("in plain view")) : FString(TEXT("no such name plate now"));
	if ((Seen != nullptr) == (Shown != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectPlate %s %d: yes, %s"), *NamePart, Shown, *Said);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectPlate %s %d: NO, %s"), *NamePart, Shown, *Said);
	}
}
