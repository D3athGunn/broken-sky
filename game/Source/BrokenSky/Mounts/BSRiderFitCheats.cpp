#include "BSRiderFitCheats.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

void UBSRiderFitCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSRiderFitCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSRiderFitCheats>(Manager));
		}
	}));
}

UBSMountComponent* UBSRiderFitCheats::GetMount() const
{
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	return Hero ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
}

void UBSRiderFitCheats::BSRiderFit(int32 On)
{
	if (UBSMountComponent* Mount = GetMount())
	{
		Mount->bRiderFit = On != 0;
		UE_LOG(LogBrokenSky, Display, TEXT("BSRiderFit: the rider's fit is %s"), Mount->bRiderFit ? TEXT("on") : TEXT("off"));
	}
}

void UBSRiderFitCheats::BSRiderFitMarks(int32 On)
{
	if (UBSMountComponent* Mount = GetMount())
	{
		Mount->bShowFitMarks = On != 0;
	}
}

void UBSRiderFitCheats::BSRiderFitTry(int32 On, float Out, float Ahead, float Up, float KneeOut)
{
	if (UBSMountComponent* Mount = GetMount())
	{
		Mount->TryFootPlace(On != 0, FVector(Out, Ahead, Up), KneeOut);
		UE_LOG(LogBrokenSky, Display, TEXT("BSRiderFitTry: %s"), On != 0 ? *FString::Printf(TEXT("the left foot at %.1f out, %.1f ahead, %.1f up, the knee pushed %.1f out"), Out, Ahead, Up, KneeOut) : TEXT("the data's place again"));
	}
}

void UBSRiderFitCheats::BSRiderFitCheck(const FString& Label)
{
	if (const UBSMountComponent* Mount = GetMount())
	{
		TArray<FString> Lines;
		Mount->DescribeFit(Label, Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSRiderFitCheck %s"), *Line);
		}
	}
}

void UBSRiderFitCheats::BSRiderFitWatch(FName Part, float Yaw, float Pitch, float Distance)
{
	APlayerController* Controller = GetPlayerController();
	const UBSMountComponent* Mount = GetMount();
	UWorld* World = GetWorld();
	if (!Controller || !Mount || !World)
	{
		return;
	}
	AActor* Hero = Mount->GetOwner();
	const FVector At = Mount->GetFitPlace(Part);
	const FRotator Along(Pitch, Hero->GetActorRotation().Yaw + Yaw, 0.f);
	const FVector Eye = At - Along.Vector() * Distance;
	ACameraActor* Watch = Camera.Get();
	if (!Watch)
	{
		Watch = World->SpawnActor<ACameraActor>(Eye, Along);
		Camera = Watch;
	}
	if (Watch)
	{
		// It rides with him, so a picture at a gallop shows the same part as one at a stand.
		Watch->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Watch->SetActorLocationAndRotation(Eye, Along);
		Watch->AttachToActor(Hero, FAttachmentTransformRules::KeepWorldTransform);
		Watch->GetCameraComponent()->SetFieldOfView(40.f);
		Watch->GetCameraComponent()->SetConstraintAspectRatio(false);
		Controller->SetViewTarget(Watch);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSRiderFitWatch: %s from %.0f cm, yaw %.0f against his facing, pitch %.0f"), *Part.ToString(), Distance, Yaw, Pitch);
}

void UBSRiderFitCheats::BSRiderFitWatchOff()
{
	APlayerController* Controller = GetPlayerController();
	if (Controller && Controller->GetPawn())
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
}

// ---------------------------------------------------------------------------------------------- the gallop

void UBSRiderFitCheats::BSGallopKey(FName Action, float Seconds)
{
	if (Action == TEXT("ready"))
	{
		const UWorld* World = GetWorld();
		if (!World || !GetMount() || GallopReadyHandle.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSGallopKey ready: NO (no world, no mount, or a wait for ready is already on)"));
			return;
		}
		GallopReadyUntil = World->GetTimeSeconds() + FMath::Max(Seconds, 0.1f);
		GallopReadyHandle = FWorldDelegates::OnWorldTickStart.AddUObject(this, &UBSRiderFitCheats::OnTickGallopReady);
		UE_LOG(LogBrokenSky, Display, TEXT("BSGallopKey ready: Shift will be pressed when the gallop reads ready (at most %.1f s)"), Seconds);
		return;
	}
	const bool bDown = Action == TEXT("down");
	if (!FSlateApplication::IsInitialized() || (!bDown && Action != TEXT("up")))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSGallopKey: down, up or ready, not '%s'"), *Action.ToString());
		return;
	}
	PressShift(bDown);
}

void UBSRiderFitCheats::OnTickGallopReady(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || !GallopReadyHandle.IsValid())
	{
		return;
	}
	const UBSMountComponent* Mount = GetMount();
	const bool bReady = Mount && Mount->GetGallopState() == EBSGallopState::Ready;
	if (!bReady && World->GetTimeSeconds() < GallopReadyUntil)
	{
		return;
	}
	FWorldDelegates::OnWorldTickStart.Remove(GallopReadyHandle);
	GallopReadyHandle.Reset();
	if (!bReady)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGallopKey ready: NO (the gallop never read ready in time; the charge is at %.0f percent)"), Mount ? Mount->GetGallopCharge() * 100.f : -1.f);
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSGallopKey ready: yes, ready at %.2f s with the charge at %.1f percent (the floor %.0f): Shift pressed"), World->GetTimeSeconds(),
		Mount->GetGallopCharge() * 100.f, UBSMountComponent::GetGallopChargeFloor() * 100.f);
	PressShift(true);
}

void UBSRiderFitCheats::PressShift(bool bDown)
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	// As BSUIKey presses a key, but held: the press and the let-go come in two commands.
	const FKey Key = EKeys::LeftShift;
	const uint32* KeyCode = nullptr;
	const uint32* CharCode = nullptr;
	FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
	const FKeyEvent Event(Key, FModifierKeysState(), 0, false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
	FSlateApplication& Slate = FSlateApplication::Get();
	if (bDown)
	{
		Slate.ProcessKeyDownEvent(Event);
	}
	else
	{
		Slate.ProcessKeyUpEvent(Event);
	}
	const APlayerController* Controller = GetPlayerController();
	UE_LOG(LogBrokenSky, Display, TEXT("BSGallopKey: Shift %s"), bDown ? TEXT("pressed and held") : TEXT("let go"));
	if (Controller && !bDown == Controller->IsInputKeyDown(Key))
	{
		// The game takes the key on its next input tick; a viewport without the keyboard never does.
		UE_LOG(LogBrokenSky, Display, TEXT("BSGallopKey: the player's keys show Shift %s for now"), Controller->IsInputKeyDown(Key) ? TEXT("down") : TEXT("up"));
	}
}

void UBSRiderFitCheats::BSGallopLog(int32 On)
{
	if (UBSMountComponent* Mount = GetMount())
	{
		Mount->bLogGallop = On != 0;
	}
}

void UBSRiderFitCheats::BSGallopStatus(const FString& Label)
{
	const UBSMountComponent* Mount = GetMount();
	const APlayerController* Controller = GetPlayerController();
	const bool bShift = Controller && Controller->IsInputKeyDown(EKeys::LeftShift);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGallopStatus %s: %s, Shift %s"), *Label, Mount ? *Mount->DescribeGallop() : TEXT("no hero"), bShift ? TEXT("down") : TEXT("up"));
}

void UBSRiderFitCheats::BSGallopMeasure(const FString& Label, float Seconds)
{
	if (UBSMountComponent* Mount = GetMount())
	{
		Mount->BeginGallopMeasure(Seconds, Label);
	}
}

void UBSRiderFitCheats::BSGallopExpect(FName What, const FString& Value, float Max)
{
	const UBSMountComponent* Mount = GetMount();
	const AActor* Hero = Mount ? Mount->GetOwner() : nullptr;
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGallopExpect %s: the player has no hero"), *What.ToString());
		return;
	}
	bool bOk = false;
	FString Seen;
	FString Wanted;
	if (What == TEXT("state"))
	{
		const EBSGallopState State = Mount->GetGallopState();
		Seen = State == EBSGallopState::Galloping ? TEXT("galloping") : State == EBSGallopState::Ready ? TEXT("ready") : TEXT("recovering");
		Wanted = Value;
		bOk = Seen == Value;
	}
	else
	{
		const float Min = FCString::Atof(*Value);
		float Speed = 0.f;
		float Rate = 0.f;
		Mount->GetMeasured(Speed, Rate);
		float Number = 0.f;
		if (What == TEXT("speed"))
		{
			Number = static_cast<float>(Hero->GetVelocity().Size2D());
		}
		else if (What == TEXT("charge"))
		{
			Number = Mount->GetGallopCharge();
		}
		else if (What == TEXT("measured"))
		{
			Number = Speed;
		}
		else if (What == TEXT("rate"))
		{
			Number = Rate;
		}
		else if (What == TEXT("lasted"))
		{
			Number = Mount->GetLastGallopSeconds();
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSGallopExpect: no check '%s' (state, speed, charge, measured, rate, lasted)"), *What.ToString());
			return;
		}
		Seen = FString::Printf(TEXT("%.2f"), Number);
		Wanted = FString::Printf(TEXT("%.2f to %.2f"), Min, Max);
		bOk = Number >= Min && Number <= Max;
	}
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGallopExpect %s %s: yes (%s)"), *What.ToString(), *Wanted, *Seen);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGallopExpect %s %s: NO (%s; %s)"), *What.ToString(), *Wanted, *Seen, *Mount->DescribeGallop());
	}
}
