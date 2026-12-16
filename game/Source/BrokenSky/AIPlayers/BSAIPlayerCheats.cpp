#include "BSAIPlayerCheats.h"
#include "BSAIPlayerSettings.h"
#include "BSAIPlayerSubsystem.h"
#include "BSQuestSubsystem.h"
#include "BSChatSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSEmoteComponent.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

void UBSAIPlayerCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSAIPlayerCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSAIPlayerCheats>(Manager));
		}
	}));
}

UBSAIPlayerSubsystem* UBSAIPlayerCheats::GetSubsystem() const
{
	return UBSAIPlayerSubsystem::Get(this);
}

void UBSAIPlayerCheats::BSAISpawn(int32 Count)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->StartPopulation(Count > 0 ? Count : -1);
	}
}

void UBSAIPlayerCheats::BSAISpawnOn(int32 Count, int32 ZoneRoutes)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->StartPopulationOn(Count > 0 ? Count : -1, ZoneRoutes != 0);
	}
}

void UBSAIPlayerCheats::BSAIClear()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->StopPopulation();
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIClear: nobody left"));
	}
}

void UBSAIPlayerCheats::BSAIOnline(int32 Count)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SetOnlineTarget(Count);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIOnline: %d wanted, %d online now"), Count, Subsystem->GetOnlineCount());
	}
}

void UBSAIPlayerCheats::BSAIPopulation()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogPopulation();
	}
}

void UBSAIPlayerCheats::BSAIStats(int32 Reset)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogStats(Reset != 0);
	}
}

void UBSAIPlayerCheats::BSAISpreadWays(int32 On)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SetSpreadWays(On);
	}
}

void UBSAIPlayerCheats::BSAIFrames(float Seconds)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->MeasureFrames(Seconds);
	}
}

void UBSAIPlayerCheats::BSAIDebug(int32 On)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SetDebugDraw(On != 0);
	}
}

void UBSAIPlayerCheats::BSAITeleport(FName Place, float OffsetX, float OffsetY)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Where;
	if (!Subsystem || !Subsystem->FindPlaceLocation(Place, Where))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSAITeleport: no place '%s' on the routes (BSAISpawn first)"), *Place.ToString());
		return;
	}
	BSAITeleportXY(static_cast<float>(Where.X) + OffsetX, static_cast<float>(Where.Y) + OffsetY);
}

void UBSAIPlayerCheats::BSAIWorldCheck(float Minutes)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->StartWorldCheck(Minutes);
	}
}

void UBSAIPlayerCheats::BSAIWorldCheckStation(FName Station, float X, float Y)
{
	BSAITeleportXY(X, Y);
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->NoteWorldCheckStation(Station.ToString());
	}
}

void UBSAIPlayerCheats::BSAIGroundScan(float Step, int32 Strict)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ScanRouteGround(Step, Strict != 0);
	}
}

void UBSAIPlayerCheats::BSAIExpectReach(float Radius, int32 Strict)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->CheckReach(Radius, Strict != 0);
	}
}

void UBSAIPlayerCheats::BSAIWayProbe(float X, float Y, float ToX, float ToY)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ProbeWay(FVector2D(X, Y), FVector2D(ToX, ToY));
	}
}

void UBSAIPlayerCheats::BSAIExpectWayEnds(int32 Strict, const FString& Names)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectWayEnds(Strict != 0, Names);
	}
}

void UBSAIPlayerCheats::BSAIExpectStandsOpen(const FString& Names, int32 Draws, float X, float Y)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectStandsOpen(Names, FMath::Clamp(Draws, 1, 5000), FVector2D(X, Y));
	}
}

void UBSAIPlayerCheats::BSAIStandMarks(FName Place, float Step, float Reach, float Seconds, float X, float Y)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->MarkStands(Place, Step, Reach, Seconds, FVector2D(X, Y));
	}
}

void UBSAIPlayerCheats::BSAIFloodLog()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogFloods();
	}
}

void UBSAIPlayerCheats::BSAIExpectFloods(const FString& Shut, int32 Places)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectFloods(Shut, Places);
	}
}

void UBSAIPlayerCheats::BSAIExpectStandTaken(FName Place, float X, float Y)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectStandTaken(Place, FVector2D(X, Y));
	}
}

void UBSAIPlayerCheats::BSAIExpectSpot(FName Place, float X, float Y, int32 Given, int32 Count)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectSpot(Place, FVector2D(X, Y), Given != 0, Count);
	}
}

void UBSAIPlayerCheats::BSAISpotMarks(FName Place, float X, float Y, float Reach, float Seconds)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->MarkSpots(Place, FVector2D(X, Y), Reach, Seconds);
	}
}

void UBSAIPlayerCheats::BSAIExpectSpotRelease(FName Place, float FromX, float FromY, float ToX, float ToY)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectSpotRelease(Place, FVector2D(FromX, FromY), FVector2D(ToX, ToY));
	}
}

void UBSAIPlayerCheats::BSAIExpectNoRoadKept(float X, float Y, float Radius)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectNoRoadKept(FVector2D(X, Y), Radius);
	}
}

void UBSAIPlayerCheats::BSAIExpectRiders(float X, float Y, float Radius, int32 Inside)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectRiders(FVector2D(X, Y), FMath::Max(Radius, 100.f), Inside != 0);
	}
}

void UBSAIPlayerCheats::BSAIWorldCheckEnd(int32 Strict)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->EndWorldCheck(Strict != 0);
	}
}

void UBSAIPlayerCheats::BSAITeleportXY(float X, float Y)
{
	APlayerController* Controller = GetPlayerController();
	ACharacter* Body = Controller ? Controller->GetCharacter() : nullptr;
	UWorld* World = GetWorld();
	if (!Body || !World)
	{
		return;
	}
	// The ground under the point, from far above.
	FVector Ground(X, Y, Body->GetActorLocation().Z);
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("BSAITeleport"), false, Body);
	if (World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 100000.0), FVector(X, Y, -100000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		Ground = Hit.ImpactPoint;
	}
	const float HalfHeight = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Body->SetActorLocation(Ground + FVector(0.f, 0.f, HalfHeight + 3.f), false, nullptr, ETeleportType::TeleportPhysics);
	Body->GetCharacterMovement()->StopMovementImmediately();
	UE_LOG(LogBrokenSky, Display, TEXT("BSAITeleport: the player is at x=%.0f y=%.0f z=%.0f"), Ground.X, Ground.Y, Ground.Z);
}

void UBSAIPlayerCheats::BSAIFastForward(float Seconds)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->FastForward(Seconds > 0.f ? Seconds : 60.f);
	}
}

void UBSAIPlayerCheats::BSAIChatDump(int32 Count)
{
	if (const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this))
	{
		Chat->DumpToLog(Count);
	}
}

void UBSAIPlayerCheats::BSAIChatReport(float Seconds)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogChatReport(Seconds > 0.f ? Seconds : 60.f);
	}
}

void UBSAIPlayerCheats::BSAIChatLog(int32 On)
{
	if (UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this))
	{
		Chat->SetLogMessages(On != 0);
	}
}

void UBSAIPlayerCheats::BSAILevel(const FString& Level)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		return;
	}
	const FString Word = Level.ToLower();
	if (Word == TEXT("full")) { Subsystem->ForceLevel(EBSAISimLevel::Full); }
	else if (Word == TEXT("cheap")) { Subsystem->ForceLevel(EBSAISimLevel::Cheap); }
	else if (Word == TEXT("counted") || Word == TEXT("abstract")) { Subsystem->ForceLevel(EBSAISimLevel::Abstract); }
	else { Subsystem->ForceLevel(EBSAISimLevel::Offline); }
	UE_LOG(LogBrokenSky, Display, TEXT("BSAILevel: %s"), Word.IsEmpty() ? TEXT("auto") : *Word);
}

void UBSAIPlayerCheats::BSAIRide(int32 Count)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		const int32 Sent = Subsystem->SendRiders(Count > 0 ? Count : 6);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIRide: %d heroes sent on a ride"), Sent);
	}
}

void UBSAIPlayerCheats::BSAIGather()
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	const APlayerController* Controller = GetPlayerController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (Subsystem && Pawn)
	{
		const bool bStarted = Subsystem->StartGatheringNear(Pawn->GetActorLocation());
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIGather: %s"), bStarted ? TEXT("a circle is forming") : TEXT("nobody free to start one, or no spot for it"));
	}
}

void UBSAIPlayerCheats::BSAIGreet(const FString& Must, int32 Not)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		FString Who;
		FString Text;
		const FString Wanted = Must.Replace(TEXT("_"), TEXT(" "));
		if (Subsystem->GreetNow(Who, Text) && !Text.IsEmpty())
		{
			const bool bHolds = Text.Contains(Wanted, ESearchCase::IgnoreCase);
			if (Wanted.IsEmpty() || bHolds == (Not == 0))
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSAIGreet %s: yes, %s says: %s"), *Must, *Who, *Text);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSAIGreet %s: NO, %s says: %s"), *Must, *Who, *Text);
			}
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIGreet: NO, no AI player in earshot had a greeting that names the player"));
		}
	}
}

void UBSAIPlayerCheats::BSAIInvite()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		const bool bAsked = Subsystem->InviteNow();
		FBSHeroIdentity Who;
		Subsystem->GetIdentity(Subsystem->GetPendingInvite(), Who);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIInvite: %s"), bAsked ? *FString::Printf(TEXT("%s whispered an invite"), *Who.Name) : TEXT("nobody asked"));
	}
}

void UBSAIPlayerCheats::BSAIAccept()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		// A recruiter's guild invite first if one is open, else a group invite.
		if (Subsystem->AcceptGuildInvite())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIAccept: the player joined the guild"));
			return;
		}
		const bool bJoined = Subsystem->AcceptInvite();
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIAccept: %s"), bJoined ? TEXT("joined") : TEXT("no invite is open"));
	}
}

void UBSAIPlayerCheats::BSAIDecline()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->DeclineInvite();
	}
}

void UBSAIPlayerCheats::BSAIEmote(FName EmoteName)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		const FName Emote = EmoteName.IsNone() ? FName(TEXT("wave")) : EmoteName;
		// The player's hero plays it as the chat's /wave does (its emote component), then the AI players answer.
		const APlayerController* Controller = GetPlayerController();
		UBSEmoteComponent* Own = Controller && Controller->GetPawn() ? Controller->GetPawn()->FindComponentByClass<UBSEmoteComponent>() : nullptr;
		if (Own)
		{
			Own->RequestEmote(Emote);
		}
		Subsystem->PlayerEmoted(Emote);
	}
}

void UBSAIPlayerCheats::ViewFrom(const FVector& Eye, const FVector& At, float FieldOfView, float Across, float Down)
{
	APlayerController* Controller = GetPlayerController();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return;
	}
	ACameraActor* Camera = TestCamera.Get();
	if (!Camera)
	{
		Camera = World->SpawnActor<ACameraActor>(Eye, FRotator::ZeroRotator);
		TestCamera = Camera;
	}
	if (Camera)
	{
		Camera->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		// The point looked at lies Across and Down in the picture (16:9): the camera is turned off it by so much.
		FRotator Look = (At - Eye).Rotation();
		const float HalfAcross = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FieldOfView, 5.f, 150.f) * 0.5f));
		Look.Yaw -= FMath::RadiansToDegrees(FMath::Atan((Across - 0.5f) * 2.f * HalfAcross));
		Look.Pitch += FMath::RadiansToDegrees(FMath::Atan((Down - 0.5f) * 2.f * HalfAcross * 9.f / 16.f));
		Camera->SetActorLocationAndRotation(Eye, Look);
		Camera->GetCameraComponent()->SetFieldOfView(FieldOfView);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Controller->SetViewTarget(Camera);
	}
}

void UBSAIPlayerCheats::BSAIWatchSeated(float Distance, float Side)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Feet;
	float Yaw = 0.f;
	FString Name;
	if (!Subsystem || !Subsystem->FindNearestSeated(Feet, Yaw, Name))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchSeated: no AI player with a body is seated"));
		return;
	}
	const FVector Eye = Feet + FRotator(0.f, Yaw + Side, 0.f).Vector() * Distance + FVector(0.f, 0.f, 120.f);
	ViewFrom(Eye, Feet + FVector(0.f, 0.f, 60.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchSeated: a fixed camera %.0f cm from %s, %.0f degrees round from its front (it sits at x=%.0f y=%.0f)"), Distance, *Name, Side, Feet.X, Feet.Y);
}

void UBSAIPlayerCheats::BSAIWatchOff()
{
	APlayerController* Controller = GetPlayerController();
	if (Controller && Controller->GetPawn())
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
}

void UBSAIPlayerCheats::BSAIMounts(int32 AtLeast)
{
	if (const UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		int32 Checked = 0;
		Subsystem->LogMounts(&Checked);
		if (Checked < AtLeast)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIMounts %d: only %d riders with a body were there to look at"), AtLeast, Checked);
		}
	}
}

void UBSAIPlayerCheats::BSAISaddle(int32 Count, FName MountId)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		const int32 Asked = Subsystem->SaddleNear(Count, MountId);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAISaddle %d %s: %d AI players who stand near the player get on their own mounts"), Count, *MountId.ToString(), Asked);
	}
}

void UBSAIPlayerCheats::BSAIWatchRider(FName MountId, float Distance, float Side)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Feet;
	float Yaw = 0.f;
	FString Name;
	FName Mount;
	if (!Subsystem || !Subsystem->FindNearestRider(MountId, Feet, Yaw, Name, Mount))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchRider %s: no AI player with a body near the player is in that saddle now; the view stays where it was"), *MountId.ToString());
		return;
	}
	// From the side asked for if the rider is seen from there; else round him, and then from above the heads, until
	// nothing solid and nobody else is between the camera and him.
	const FVector At = Feet + FVector(0.f, 0.f, 130.f);
	static const float Turns[] = { 0.f, 40.f, -40.f, 80.f, -80.f, 120.f, -120.f, 160.f, -160.f };
	static const float Heights[] = { 190.f, 420.f };
	FVector Eye = Feet + FRotator(0.f, Yaw + Side, 0.f).Vector() * Distance + FVector(0.f, 0.f, 190.f);
	float Used = Side;
	bool bClear = false;
	for (const float Height : Heights)
	{
		for (const float Turn : Turns)
		{
			const FVector Try = Feet + FRotator(0.f, Yaw + Side + Turn, 0.f).Vector() * Distance + FVector(0.f, 0.f, Height);
			if (!bClear && Subsystem->IsViewClear(Try, At, Name))
			{
				Eye = Try;
				Used = Side + Turn;
				bClear = true;
			}
		}
	}
	ViewFrom(Eye, At);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchRider: a fixed camera %.0f cm from %s on %s, %.0f degrees round from his front, %.0f cm up (x=%.0f y=%.0f)%s"), Distance, *Name, *Mount.ToString(), Used,
		Eye.Z - Feet.Z, Feet.X, Feet.Y, bClear ? TEXT("") : TEXT("; no side was found from which nothing stands between"));
}

void UBSAIPlayerCheats::BSAIGoToSeated(float Distance)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	FVector Feet;
	float Yaw = 0.f;
	FString Name;
	if (!Subsystem || !Controller || !Subsystem->FindNearestSeated(Feet, Yaw, Name))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIGoToSeated: no AI player with a body is seated"));
		return;
	}
	// In front of it and a little to its side, then the camera turned to it.
	const FVector Ahead = FRotator(0.f, Yaw + 25.f, 0.f).Vector();
	const FVector Spot = Feet + Ahead * Distance;
	BSAITeleportXY(static_cast<float>(Spot.X), static_cast<float>(Spot.Y));
	const float LookYaw = static_cast<float>((Feet - Spot).Rotation().Yaw);
	Controller->SetControlRotation(FRotator(-12.f, LookYaw, 0.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIGoToSeated: %s sits at x=%.0f y=%.0f; the player stands %.0f cm in front of it"), *Name, Feet.X, Feet.Y, Distance);
}

void UBSAIPlayerCheats::BSAIEmoteNearest(FName EmoteName, int32 Look)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		FVector Where = FVector::ZeroVector;
		float Yaw = 0.f;
		if (!Subsystem->EmoteNearest(EmoteName.IsNone() ? FName(TEXT("wave")) : EmoteName, 3000.f, &Where, &Yaw, Look == 2))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIEmoteNearest: no AI player stands on foot within 30 m"));
			return;
		}
		APlayerController* Controller = GetPlayerController();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (Look == 2 && Pawn)
		{
			// From in front of him and a little to his side, at head height.
			ViewFrom(Where + FRotator(0.f, Yaw + 30.f, 0.f).Vector() * 300.f + FVector(0.f, 0.f, 45.f), Where + FVector(0.f, 0.f, 20.f));
		}
		else if (Look != 0 && Pawn)
		{
			Controller->SetControlRotation(FRotator(-8.f, static_cast<float>((Where - Pawn->GetActorLocation()).Rotation().Yaw), 0.f));
		}
	}
}

void UBSAIPlayerCheats::BSAIFace(float Yaw)
{
	APlayerController* Controller = GetPlayerController();
	APawn* Body = Controller ? Controller->GetPawn() : nullptr;
	if (IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Body))
	{
		Hero->SetFacingYaw(Yaw);
		Body->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		FRotator Control = Controller->GetControlRotation();
		Control.Yaw = Yaw;
		Controller->SetControlRotation(Control);
	}
}

void UBSAIPlayerCheats::BSAIZoom(float Notches)
{
	const APlayerController* Controller = GetPlayerController();
	if (IBSHeroPawn* Hero = Controller ? Cast<IBSHeroPawn>(Controller->GetPawn()) : nullptr)
	{
		Hero->AddZoom(Notches);
	}
}

void UBSAIPlayerCheats::BSAIPartyOf(FName ClassId, int32 Level)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		FString Name;
		const int32 Id = Subsystem->PutInPartyByClass(ClassId, Level, &Name);
		if (Id == INDEX_NONE)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyOf %s: nobody of that class is online and free"), *ClassId.ToString());
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyOf %s (TEST ONLY: a player invites, and takes people at their own level): %s is put beside the player and into his party at level %d; %d with the player now"),
				*ClassId.ToString(), *Name, Subsystem->GetPlayers()[Id].Entry.Identity.Level, Subsystem->GetPlayerPartyIds().Num());
		}
	}
}

void UBSAIPlayerCheats::BSAIPartyHere()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyHere (TEST ONLY): %d members are put beside the player"), Subsystem->BringPartyHere());
	}
}

void UBSAIPlayerCheats::BSAIPartyFight(int32 Reset)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogPartyFight(Reset != 0);
	}
}

void UBSAIPlayerCheats::BSAIExpectPartyFight(int32 Members, float MaxIdle, int32 Falls)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectPartyFight(Members, MaxIdle, Falls);
	}
}

void UBSAIPlayerCheats::BSAIPartyHealth(int32 Place, float Share)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		const bool bDone = Subsystem->SetMemberHealth(Place, Share);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyHealth %d %.2f (TEST ONLY): %s"), Place, Share, bDone ? (Share <= 0.f ? TEXT("he is struck dead") : TEXT("set")) : TEXT("no such member with a living body"));
	}
}

void UBSAIPlayerCheats::BSAIPartyFoeOn(int32 Place, FName CreatureId, float Offset, int32 Ready)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	UBSCombatComponent* Unit = Subsystem ? Subsystem->GetMemberUnit(Place) : nullptr;
	UWorld* World = GetWorld();
	if (!Unit || !Creatures || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyFoeOn %d (TEST ONLY): no such member with a living body"), Place);
		return;
	}
	if (CreatureId.IsNone())
	{
		CreatureId = TEXT("cr_rimcutter_chiseler");
	}
	// The bodies already there: only the one this camp makes is set on him (the judge's read of the answers: an older
	// one near the spot must not be taken for it).
	const FVector At = Unit->GetUnitLocation() + FVector(Offset, 0.f, 0.f);
	TArray<ABSCreature*> Near;
	Creatures->GetCreaturesNear(At, 400.f, Near);
	TArray<TWeakObjectPtr<ABSCreature>> Before;
	for (ABSCreature* Body : Near)
	{
		Before.Add(Body);
	}
	const int32 Camp = Creatures->AddCamp(CreatureId, At, 1.f, 1);
	if (Camp == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyFoeOn %d %s (TEST ONLY): NO, no such kind of creature"), Place, *CreatureId.ToString());
		return;
	}
	// His cooldowns over (Ready 1, once for each foe of his): what he used in an earlier fight of the test must not keep
	// him from it now.
	if (Ready != 0)
	{
		Unit->ResetForTest();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyFoeOn %d %s (TEST ONLY): %smade %.0f cm from %s at x=%.0f y=%.0f"), Place, *CreatureId.ToString(),
		Ready != 0 ? TEXT("his cooldowns over, ") : TEXT(""), Offset, *Unit->GetUnitName(), At.X, At.Y);
	// Set on him (the judge's read of the merge, 3 Dec 2026): left to itself a new creature takes whoever of the party is
	// nearest or struck it first, and the member it was made for may never be fought at arm's length. A camp makes its
	// body on the creatures' next tick, so this waits a quarter of a second.
	const TWeakObjectPtr<UBSCombatComponent> Him(Unit);
	const TWeakObjectPtr<UBSCreatureSubsystem> Kinds(Creatures);
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [Him, Kinds, CreatureId, At, Place, Before]()
	{
		UBSCombatComponent* Member = Him.Get();
		UBSCreatureSubsystem* Subsystem = Kinds.Get();
		if (!Member || Member->IsDead() || !Subsystem)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyFoeOn %d %s (TEST ONLY): NO, the member is gone or dead before his foe came"), Place, *CreatureId.ToString());
			return;
		}
		TArray<ABSCreature*> Round;
		Subsystem->GetCreaturesNear(At, 400.f, Round);
		int32 Set = 0;
		for (ABSCreature* Body : Round)
		{
			if (Body && Body->GetCreatureId() == CreatureId && !Before.Contains(TWeakObjectPtr<ABSCreature>(Body)))
			{
				Body->EngageNow(Member);
				++Set;
			}
		}
		if (Set != 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyFoeOn %d %s (TEST ONLY): NO, %d new ones beside him where one was made"), Place, *CreatureId.ToString(), Set);
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyFoeOn %d %s (TEST ONLY): the new one set on %s"), Place, *CreatureId.ToString(), *Member->GetUnitName());
		}
	}), 0.25f, false);
}

void UBSAIPlayerCheats::BSAIPartyRace(int32 Place, FName RaceId)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	UBSCombatComponent* Unit = Subsystem ? Subsystem->GetMemberUnit(Place) : nullptr;
	if (!Unit || RaceId.IsNone())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyRace %d %s (TEST ONLY): NO, %s"), Place, *RaceId.ToString(), !Unit ? TEXT("no such member with a living body") : TEXT("say a race"));
		return;
	}
	Unit->SetRaceForTest(RaceId);
	const FBSRaceSpec* Race = Unit->GetRace();
	if (!Race || Race->Id != RaceId)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIPartyRace %d %s (TEST ONLY): NO, %s has no such race in the data"), Place, *RaceId.ToString(), *Unit->GetUnitName());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyRace %d %s (TEST ONLY): %s is of the race %s for combat (%s on slot 7), his body unchanged"), Place, *RaceId.ToString(), *Unit->GetUnitName(),
		*Race->Name, *Race->Ability.Name);
}

void UBSAIPlayerCheats::BSAIExpectUsed(int32 Place, FName SkillId, int32 AtLeast)
{
	if (const UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectPartyUsed(Place, SkillId, AtLeast);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectUsed %d %s %d: NO, no AI players here"), Place, *SkillId.ToString(), AtLeast);
	}
}

void UBSAIPlayerCheats::BSAILeave()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		TArray<int32> Members;
		for (const FBSAIPlayer& P : Subsystem->GetPlayers())
		{
			if (P.bInPlayerParty)
			{
				Members.Add(P.Id);
			}
		}
		for (int32 Id : Members)
		{
			Subsystem->SetInPlayerParty(Id, false);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAILeave: %d left the player's party"), Members.Num());
	}
}

void UBSAIPlayerCheats::BSAISessions(float MinSeconds, float MaxSeconds)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SetSessionSeconds(MinSeconds, MaxSeconds);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAISessions: %.0f to %.0f s"), MinSeconds, FMath::Max(MaxSeconds, MinSeconds));
	}
}

void UBSAIPlayerCheats::BSAINear(float Radius)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	const APlayerController* Controller = GetPlayerController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Subsystem || !Pawn)
	{
		return;
	}
	const float Reach = Radius > 0.f ? Radius : 1500.f;
	TArray<FBSNearbyHero> Heroes;
	Subsystem->GetHeroesNear(Pawn->GetActorLocation(), Reach, Heroes);
	TArray<FBSMinimapPoint> Points;
	Subsystem->GetMinimapPoints(Pawn->GetActorLocation(), 20000.f, Points);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAINear: %d heroes with a body within %.0f cm for name plates; %d dots within 200 m for the minimap"), Heroes.Num(), Reach, Points.Num());
	for (int32 Index = 0; Index < Heroes.Num() && Index < 12; ++Index)
	{
		const FBSNearbyHero& Near = Heroes[Index];
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINear %2d: %s <%s> level %d %s %s%s | %.0f cm away, plate at z=%.0f | hostile=%d party=%d guild_mate=%d mounted=%d"),
			Index + 1, *Near.Identity.Name, *Near.Identity.Guild, Near.Identity.Level, *Near.Identity.RaceId.ToString(), *Near.Identity.ClassId.ToString(),
			Near.Identity.bFemale ? TEXT(" (f)") : TEXT(" (m)"), Near.Distance, Near.PlateLocation.Z,
			Near.bHostile ? 1 : 0, Near.bInPlayerParty ? 1 : 0, Near.bGuildMate ? 1 : 0, Near.bMounted ? 1 : 0);
	}
}

void UBSAIPlayerCheats::BSAIGuild(const FString& Guild)
{
	const APlayerController* Controller = GetPlayerController();
	if (IBSHeroPawn* Hero = Controller ? Cast<IBSHeroPawn>(Controller->GetPawn()) : nullptr)
	{
		Hero->EditIdentity().Guild = Guild.Replace(TEXT("_"), TEXT(" "));
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIGuild: the player's guild is '%s'"), *Hero->GetIdentity().Guild);
	}
}

// ------------------------------------------------------------------------------------------------ seats of the level

void UBSAIPlayerCheats::BSAIGroundWatch()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->StartGroundWatch();
	}
}

void UBSAIPlayerCheats::BSAIProbeE7()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ProbeE7();
	}
}

void UBSAIPlayerCheats::BSAIProbeScreen()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ProbeScreen();
	}
}

void UBSAIPlayerCheats::BSAIDressing(float Radius)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogDressing(Radius);
	}
}

void UBSAIPlayerCheats::BSAIPlacesLook(const FString& Label)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogPlace(Label);
	}
}

void UBSAIPlayerCheats::BSAIExpectPlaces(int32 BeforeRun)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectPlaces(BeforeRun != 0);
	}
}

void UBSAIPlayerCheats::BSAIBeforeE7(int32 On)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->bBeforeE7 = On != 0;
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIBeforeE7: the AI players' code answers as it %s"), On != 0 ? TEXT("did before piece E7 (a test's before run)") : TEXT("does now"));
	}
}

void UBSAIPlayerCheats::BSAIExpectGround(int32 AtLeastLooks, int32 AtLeastFarRiderLooks)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectGround(AtLeastLooks, AtLeastFarRiderLooks);
	}
}

void UBSAIPlayerCheats::BSAILookFrom(float X, float Y, float Up, float AtX, float AtY, float AtUp)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	auto Solid = [World](float PX, float PY)
	{
		FHitResult Hit;
		FVector At(PX, PY, 0.0);
		if (World->LineTraceSingleByObjectType(Hit, FVector(PX, PY, 100000.0), FVector(PX, PY, -100000.0), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(TEXT("BSAILookFrom"), false)))
		{
			At = Hit.ImpactPoint;
		}
		return At;
	};
	const FVector Eye = Solid(X, Y) + FVector(0.f, 0.f, Up);
	const FVector At = Solid(AtX, AtY) + FVector(0.f, 0.f, AtUp);
	ViewFrom(Eye, At);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAILookFrom: a fixed camera at x=%.0f y=%.0f z=%.0f looks at x=%.0f y=%.0f z=%.0f"), Eye.X, Eye.Y, Eye.Z, At.X, At.Y, At.Z);
}

void UBSAIPlayerCheats::BSAIWayLog(int32 On)
{
	GetMutableDefault<UBSAIPlayerSettings>()->bWayLog = On != 0;
}

void UBSAIPlayerCheats::BSAISeats(int32 Reset)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogSeats(Reset != 0);
	}
}

void UBSAIPlayerCheats::BSAISeatLog(int32 On)
{
	GetMutableDefault<UBSAIPlayerSettings>()->bSeatLog = On != 0;
}

void UBSAIPlayerCheats::BSAISendToSeat(FName Seat, const FString& Body)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SendToSeat(Seat, Body);
	}
}

void UBSAIPlayerCheats::BSAIExpectClearView()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectClearView();
	}
}

void UBSAIPlayerCheats::BSAIExpectSeats(int32 AtLeast)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectSeats(AtLeast);
	}
}

void UBSAIPlayerCheats::BSAIWatchSeat(float Distance, float Side, float Height, const FString& Body)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Feet;
	float Yaw = 0.f;
	FString Name;
	FName Seat;
	if (!Subsystem || !Subsystem->FindNearestOnSeat(Body, Feet, Yaw, Name, Seat))
	{
		if (Body.IsEmpty())
		{
			// Nobody happens to sit at this moment of the village's day: that is no fault.
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchSeat: no AI player with a body sits on a seat at this moment; the view stays where it was"));
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIWatchSeat: NO, no AI player of the body %s with a body sits on a seat now; the view stays where it was"), *Body);
		}
		return;
	}
	const FVector Eye = Feet + FRotator(0.f, Yaw + Side, 0.f).Vector() * Distance + FVector(0.f, 0.f, Height);
	// The seated body is behind its feet and low: the look goes to its lap.
	ViewFrom(Eye, Feet + FRotator(0.f, Yaw, 0.f).Vector() * -20.f + FVector(0.f, 0.f, 75.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchSeat: a fixed camera %.0f cm from %s on %s, %.0f degrees round from his front, %.0f cm up (his feet x=%.0f y=%.0f z=%.0f, facing %.0f)"), Distance, *Name, *Seat.ToString(), Side, Height,
		Feet.X, Feet.Y, Feet.Z, Yaw);
}

void UBSAIPlayerCheats::BSAIGoToSeat(float Distance, const FString& Body)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	FVector Feet;
	float Yaw = 0.f;
	FString Name;
	FName Seat;
	if (!Subsystem || !Controller || !Subsystem->FindNearestOnSeat(Body, Feet, Yaw, Name, Seat))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIGoToSeat: NO, no AI player%s%s with a body sits on a seat now"), Body.IsEmpty() ? TEXT("") : TEXT(" of the body "), *Body);
		return;
	}
	const FVector Spot = Feet + FRotator(0.f, Yaw + 25.f, 0.f).Vector() * Distance;
	BSAITeleportXY(static_cast<float>(Spot.X), static_cast<float>(Spot.Y));
	BSAIWatchOff();
	Controller->SetControlRotation(FRotator(-8.f, static_cast<float>((Feet - Spot).Rotation().Yaw), 0.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIGoToSeat: %s sits on %s; the player stands %.0f cm in front of him and looks at him"), *Name, *Seat.ToString(), Distance);
}

void UBSAIPlayerCheats::BSAISitPlayer(FName On, float Distance)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	const FName Seat = Subsystem ? Subsystem->FindSeatNobodyHas(On) : FName();
	if (Seat.IsNone() || !Controller)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAISitPlayer: NO, no seat of %s is free of AI players"), *On.ToString());
		return;
	}
	BSAIWatchOff();
	UE_LOG(LogBrokenSky, Display, TEXT("BSAISitPlayer: the player is put before %s (F, BSQuestUse, seats him)"), *Seat.ToString());
	Controller->ConsoleCommand(FString::Printf(TEXT("BSQuestSeatGoto %s %.0f"), *Seat.ToString(), Distance), true);
}

void UBSAIPlayerCheats::BSAISeatRace(const FString& Body)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	RaceSeat = NAME_None;
	RaceName.Reset();
	if (!Subsystem || !Controller)
	{
		return;
	}
	// The free seat nearest the player, and an AI player sent to it.
	if (!Subsystem->SendToSeat(NAME_None, Body, &RaceName, &RaceSeat) || RaceSeat.IsNone())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAISeatRace: NO, nobody could be sent to a seat"));
		return;
	}
	BSAIWatchOff();
	UE_LOG(LogBrokenSky, Display, TEXT("BSAISeatRace: %s walks to %s, and the player is put before the same seat (F, BSQuestUse, takes it from him)"), *RaceName, *RaceSeat.ToString());
	Controller->ConsoleCommand(FString::Printf(TEXT("BSQuestSeatGoto %s 150"), *RaceSeat.ToString()), true);
}

void UBSAIPlayerCheats::BSAIExpectRace()
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Subsystem || !Quests || RaceSeat.IsNone())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectRace: NO, there was no race (BSAISeatRace first)"));
		return;
	}
	const FName PlayerSeat = Quests->GetPlayerSeat();
	const FName His = Subsystem->GetSeatOf(RaceName);
	const bool bYes = PlayerSeat == RaceSeat && Quests->IsPlayerSeated() && His != RaceSeat;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectRace: yes, the player sits on %s; %s gave it up and %s"), *RaceSeat.ToString(), *RaceName,
			His.IsNone() ? TEXT("does something else") : *FString::Printf(TEXT("has gone to %s"), *His.ToString()));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectRace: NO, the seat was %s; the player's seat is %s (seated: %s); %s's seat is %s"), *RaceSeat.ToString(), *PlayerSeat.ToString(),
			Quests->IsPlayerSeated() ? TEXT("yes") : TEXT("no"), *RaceName, *His.ToString());
	}
}

// ------------------------------------------------------------------------------------------------ gliders

void UBSAIPlayerCheats::BSAIGlide(int32 Count)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SendGliders(FMath::Max(Count, 1));
	}
}

void UBSAIPlayerCheats::BSAIGliders()
{
	if (const UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogGliders();
	}
}

void UBSAIPlayerCheats::BSAIUnderGlide(float Share, float Side, float LookPitch)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	FVector Ground;
	float Yaw = 0.f;
	float Height = 0.f;
	if (!Subsystem || !Controller || !Subsystem->GetGlideLineGround(Share, Side, Ground, Yaw, Height))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIUnderGlide: NO, this level has no glide line"));
		return;
	}
	BSAIWatchOff();
	BSAITeleportXY(static_cast<float>(Ground.X), static_cast<float>(Ground.Y));
	// Up the line, the way the gliders come from.
	Controller->SetControlRotation(FRotator(LookPitch, Yaw + 180.f, 0.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIUnderGlide: the player stands under the glide line at %.0f%% of its length, %.0f cm to its right; the line is %.0f m over the ground here; he looks up it towards the Leap"), Share * 100.f, Side, Height / 100.f);
}

void UBSAIPlayerCheats::BSAIWatchGlider(float Distance, float Side, float Up)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Feet;
	FVector Velocity;
	FString Name;
	FString State;
	const ABSHeroCharacter* Hero = nullptr;
	if (!Subsystem || !Subsystem->FindNearestGlider(Feet, Velocity, Name, State, Hero) || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIWatchGlider: NO, no AI player on the glide line has a body now (they have one within 160 m of the player); the view stays where it was"));
		return;
	}
	const float Yaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	const FVector Middle = Hero->GetActorLocation();
	const FVector Eye = Middle + FRotator(0.f, Yaw + Side, 0.f).Vector() * Distance + FVector(0.f, 0.f, Up);
	ViewFrom(Eye, Middle);
	if (ACameraActor* Camera = TestCamera.Get())
	{
		// It flies with him.
		Camera->AttachToActor(const_cast<ABSHeroCharacter*>(Hero), FAttachmentTransformRules::KeepWorldTransform);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchGlider: a camera flies with %s, %.0f cm from him, %.0f degrees round from his front, %.0f cm over him | %s"), *Name, Distance, Side, Up, *State);
}

void UBSAIPlayerCheats::BSAIGoToLeap(float Back, float Side)
{
	const UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	FVector Mark;
	float Yaw = 0.f;
	float Height = 0.f;
	if (!Subsystem || !Controller || !Subsystem->GetGlideLineGround(0.f, 0.f, Mark, Yaw, Height))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIGoToLeap: NO, this level has no glide line"));
		return;
	}
	const FVector Along = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector Right = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
	const FVector Spot = Mark - Along * Back + Right * Side;
	BSAIWatchOff();
	BSAITeleportXY(static_cast<float>(Spot.X), static_cast<float>(Spot.Y));
	Controller->SetControlRotation(FRotator(-6.f, static_cast<float>((Mark + Along * 400.f - Spot).Rotation().Yaw), 0.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIGoToLeap: the player stands %.0f cm behind the Leap's mark and %.0f cm to the line's right (the mark x=%.0f y=%.0f z=%.0f, the line leaves along %.0f degrees)"), Back, Side, Mark.X, Mark.Y, Mark.Z, Yaw);
}

void UBSAIPlayerCheats::BSAIWatchLeap(float Back, float Side, float Up)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Edge;
	float Yaw = 0.f;
	if (!Subsystem || !Subsystem->GetLeapEdge(Edge, Yaw))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIWatchLeap: NO, no open edge was found at the Leap (or this level has no glide line)"));
		return;
	}
	const FVector Along = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector Right = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
	ViewFrom(Edge - Along * Back + Right * Side + FVector(0.f, 0.f, Up), Edge + FVector(0.f, 0.f, 110.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIWatchLeap: a fixed camera %.0f cm before the Leap's edge, %.0f cm to the right of the gliders' run and %.0f cm up (the edge x=%.0f y=%.0f z=%.0f, they run along %.0f degrees)"), Back, Side, Up, Edge.X, Edge.Y, Edge.Z, Yaw);
}
