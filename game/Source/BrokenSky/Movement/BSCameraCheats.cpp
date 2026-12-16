#include "BSCameraCheats.h"
#include "BSCameraBoom.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "BSCameraSettings.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSMouseWatch.h"
#include "BSPlayCamera.h"
#include "BSPlayerKeys.h"
#include "BSQuestSubsystem.h"
#include "BSSwimComponent.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "SBSHud.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"
#include "Framework/Application/SlateApplication.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

namespace
{
	void AddCameraCheatsTo(UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSCameraCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSCameraCheats>(Manager));
		}
	}

	/** 0 the left button, 1 the right; -1 anything else. */
	int32 ButtonIndex(FName Button)
	{
		static const FName Left(TEXT("left"));
		static const FName Right(TEXT("right"));
		return Button == Left ? 0 : (Button == Right ? 1 : INDEX_NONE);
	}

	const FKey& ButtonKey(int32 Index)
	{
		return Index == 1 ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
	}

	float Apart(float A, float B)
	{
		return FMath::Abs(FRotator::NormalizeAxis(A - B));
	}
}

void UBSCameraCheats::RegisterWithCheatManagers(UWorld* World)
{
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = true;
		UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			AddCameraCheatsTo(Manager);
		}));
	}
	if (World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* Controller = It->Get())
			{
				AddCameraCheatsTo(Controller->CheatManager);
			}
		}
	}
}

IBSPlayerKeys* UBSCameraCheats::KeysOf(const APlayerController* Controller)
{
	return Cast<IBSPlayerKeys>(const_cast<APlayerController*>(Controller));
}

APlayerController* UBSCameraCheats::GetController(const TCHAR* Command) const
{
	APlayerController* Controller = GetPlayerController();
	if (!KeysOf(Controller))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: no player's controller"), Command);
		return nullptr;
	}
	return Controller;
}

ACharacter* UBSCameraCheats::GetHero(const TCHAR* Command) const
{
	const APlayerController* Controller = GetPlayerController();
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: the player has no hero"), Command);
	}
	return Hero;
}

bool UBSCameraCheats::PictureToAbsolute(float X, float Y, FVector2f& OutAbsolute) const
{
	if (const UBSUISubsystem* Interface = UBSUISubsystem::Get(this); Interface && Interface->GetRoot().IsValid())
	{
		OutAbsolute = Interface->GetRoot()->PictureToAbsolute(FVector2f(X, Y));
		return true;
	}
	const TSharedPtr<SViewport> Widget = (GEngine && GEngine->GameViewport) ? GEngine->GameViewport->GetGameViewportWidget() : nullptr;
	if (Widget.IsValid())
	{
		OutAbsolute = FVector2f(Widget->GetTickSpaceGeometry().GetAbsolutePosition()) + FVector2f(X, Y);
		return true;
	}
	return false;
}

void UBSCameraCheats::PressAt(const TCHAR* Command, FName Button, const FVector2f& Absolute, const FString& Where, bool bDoubleClick)
{
	if (IBSPlayerKeys* Keys = KeysOf(GetPlayerController()))
	{
		Keys->GetPlayCamera().bTestMouse = true;
	}
	const int32 Index = ButtonIndex(Button);
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (Index == INDEX_NONE || !Client || !Client->Viewport || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: want left or right, and a game with a picture"), Command);
		return;
	}
	FPress& Press = Presses[Index];
	if (Press.bDown)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: the %s button is down already"), Command, *Button.ToString());
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const FKey& Key = ButtonKey(Index);

	// The pointer comes to the point first, with no button: the game's viewport widget itself is told, so that the
	// game knows where the pointer is (that is where its click handlers read a click), now and at the start of the
	// next world ticks (KeepPointer says why). NOT a move through Slate's routing: Slate answers it with the machine's
	// real pointer, and tells the viewport that the pointer has left when that one is not over the game's window; a
	// test's click then hit or missed by where the real pointer happened to be (until 21 Nov 2026). The machine's
	// real pointer is not touched.
	KeepPointer(Absolute);

	// Who takes the press: the widgets under the point, the top one first, each with its own answer, down to the
	// game's viewport (this walk stands in for the bubbling of Slate's router; see the class comment for why).
	TSet<FKey> Held({ Key });
	for (int32 Other = 0; Other < 2; ++Other)
	{
		if (Presses[Other].bDown)
		{
			Held.Add(ButtonKey(Other));
		}
	}
	const FPointerEvent Down(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, Held, Key, 0.f, FModifierKeysState());
	FWidgetPath Path = Slate.LocateWindowUnderMouse(Absolute, Slate.GetInteractiveTopLevelWindows(), false, 0);
	static const FName ViewportType(TEXT("SViewport"));
	bool bReachedViewport = false;
	Press = FPress();
	Press.Absolute = Absolute;
	for (int32 At = Path.Widgets.Num() - 1; At >= 0; --At)
	{
		const FArrangedWidget& Arranged = Path.Widgets[At];
		if (Arranged.Widget->GetType() == ViewportType)
		{
			bReachedViewport = true;
			break;
		}
		if ((bDoubleClick ? Arranged.Widget->OnMouseButtonDoubleClick(Arranged.Geometry, Down) : Arranged.Widget->OnMouseButtonDown(Arranged.Geometry, Down)).IsEventHandled())
		{
			Press.bDown = true;
			Press.Widget = Arranged.Widget;
			Press.Geometry = Arranged.Geometry;
			LastPressTaker = Arranged.Widget->GetTypeAsString();
			UE_LOG(LogBrokenSky, Display, TEXT("%s: %s at %s: taken by the interface (%s); the game does not see this press"), Command, *Button.ToString(), *Where, *LastPressTaker);
			return;
		}
	}
	if (!bReachedViewport)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: %s at %s: the game's picture is not under that point (%d widgets there)"), Command, *Button.ToString(), *Where, Path.Widgets.Num());
		return;
	}
	Press.bDown = true;
	Press.bWorld = true;
	LastPressTaker = TEXT("world");
	const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
	Client->InputKey(FInputKeyEventArgs(Client->Viewport, Device, Key, bDoubleClick ? IE_DoubleClick : IE_Pressed, 1.f, false, 0u));
	UE_LOG(LogBrokenSky, Display, TEXT("%s: %s at %s: no widget took it, the game has the press%s"), Command, *Button.ToString(), *Where, bDoubleClick ? TEXT(" (as a double click)") : TEXT(""));
}

bool UBSCameraCheats::PicturePoint(const TCHAR* Command, float& X, float& Y, FVector2f& OutAbsolute) const
{
	const APlayerController* Controller = GetController(Command);
	if (!Controller)
	{
		return false;
	}
	if (X < 0.f || Y < 0.f)
	{
		// The middle of the picture, a third of the way down: over the hero's head, clear of the windows.
		int32 Width = 0;
		int32 Height = 0;
		Controller->GetViewportSize(Width, Height);
		X = 0.5f * Width;
		Y = 0.33f * Height;
	}
	return PictureToAbsolute(X, Y, OutAbsolute);
}

void UBSCameraCheats::BSCamPressAgain(FName Button, float X, float Y)
{
	FVector2f Absolute;
	if (PicturePoint(TEXT("BSCamPressAgain"), X, Y, Absolute))
	{
		PressAt(TEXT("BSCamPressAgain"), Button, Absolute, FString::Printf(TEXT("%.0f %.0f of the picture"), X, Y), true);
	}
}

void UBSCameraCheats::BSCamPress(FName Button, float X, float Y)
{
	FVector2f Absolute;
	if (PicturePoint(TEXT("BSCamPress"), X, Y, Absolute))
	{
		PressAt(TEXT("BSCamPress"), Button, Absolute, FString::Printf(TEXT("%.0f %.0f of the picture"), X, Y));
	}
}

void UBSCameraCheats::BSCamPressCreature(FName Button)
{
	const APlayerController* Controller = GetController(TEXT("BSCamPressCreature"));
	const ACharacter* Hero = GetHero(TEXT("BSCamPressCreature"));
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	if (!Controller || !Hero || !Creatures)
	{
		return;
	}
	TArray<ABSCreature*> Near;
	Creatures->GetCreaturesNear(Hero->GetActorLocation(), 6000.f, Near);
	Near.Sort([Hero](const ABSCreature& A, const ABSCreature& B)
	{
		return FVector::DistSquared(A.GetActorLocation(), Hero->GetActorLocation()) < FVector::DistSquared(B.GetActorLocation(), Hero->GetActorLocation());
	});
	FVector2D At;
	FVector2f Absolute;
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);
	if (Near.Num() == 0 || !Controller->ProjectWorldLocationToScreen(Near[0]->GetActorLocation(), At) || At.X < 0.0 || At.Y < 0.0 || At.X >= Width || At.Y >= Height
		|| !PictureToAbsolute(static_cast<float>(At.X), static_cast<float>(At.Y), Absolute))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPressCreature: no creature in the picture (%d within 60 m)"), Near.Num());
		return;
	}
	PressAt(TEXT("BSCamPressCreature"), Button, Absolute, FString::Printf(TEXT("%.0f %.0f of the picture, on %s"), At.X, At.Y, *Near[0]->GetName()));
}

void UBSCameraCheats::BSCamPressBody(FName Button)
{
	const APlayerController* Controller = GetController(TEXT("BSCamPressBody"));
	const ACharacter* Hero = GetHero(TEXT("BSCamPressBody"));
	if (!Controller || !Hero)
	{
		return;
	}
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);
	// The nearest body in the picture that is not his own: a person, an AI player, a creature. Its chest, and not
	// in the picture's lowest fifth, where the bars are.
	const ACharacter* Best = nullptr;
	FVector2D BestAt = FVector2D::ZeroVector;
	double BestDistance = FMath::Square(4000.0);
	for (TActorIterator<ACharacter> It(Hero->GetWorld()); It; ++It)
	{
		const ACharacter* Body = *It;
		FVector2D At;
		const double Distance = FVector::DistSquared(Body->GetActorLocation(), Hero->GetActorLocation());
		if (Body != Hero && Distance < BestDistance && Body->WasRecentlyRendered(0.5f) && Controller->ProjectWorldLocationToScreen(Body->GetActorLocation() + FVector(0.0, 0.0, 20.0), At)
			&& At.X > 0.1 * Width && At.X < 0.9 * Width && At.Y > 0.1 * Height && At.Y < 0.8 * Height)
		{
			Best = Body;
			BestAt = At;
			BestDistance = Distance;
		}
	}
	FVector2f Absolute;
	if (!Best || !PictureToAbsolute(static_cast<float>(BestAt.X), static_cast<float>(BestAt.Y), Absolute))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPressBody: nobody within 40 m in the picture"));
		return;
	}
	PressAt(TEXT("BSCamPressBody"), Button, Absolute, FString::Printf(TEXT("%.0f %.0f of the picture, on %s, %.0f cm away"), BestAt.X, BestAt.Y, *Best->GetName(), FMath::Sqrt(BestDistance)));
}

void UBSCameraCheats::BSCamPressPlate(FName Button)
{
	const APlayerController* Controller = GetController(TEXT("BSCamPressPlate"));
	const ACharacter* Hero = GetHero(TEXT("BSCamPressPlate"));
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	const TSharedPtr<SBSWorldLayer> Layer = (Interface && Interface->GetRoot().IsValid()) ? Interface->GetRoot()->GetWorldLayer() : nullptr;
	if (!Controller || !Hero || !Layer.IsValid())
	{
		return;
	}
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);
	const AActor* Best = nullptr;
	FVector2f BestAbsolute = FVector2f::ZeroVector;
	FVector2f BestPixel = FVector2f::ZeroVector;
	double BestDistance = TNumericLimits<double>::Max();
	for (TActorIterator<APawn> It(Hero->GetWorld()); It; ++It)
	{
		const APawn* Body = *It;
		FVector2f Absolute;
		const double Distance = FVector::DistSquared(Body->GetActorLocation(), Hero->GetActorLocation());
		if (Body == Hero || Distance >= BestDistance || !Layer->GetPlateCentre(Body, Absolute))
		{
			continue;
		}
		const FVector2f Pixel = Interface->GetRoot()->AbsoluteToPicture(Absolute);
		if (Pixel.X > 0.05f * Width && Pixel.X < 0.95f * Width && Pixel.Y > 0.05f * Height && Pixel.Y < 0.8f * Height)
		{
			Best = Body;
			BestAbsolute = Absolute;
			BestPixel = Pixel;
			BestDistance = Distance;
		}
	}
	if (!Best)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPressPlate: no name plate in the picture"));
		return;
	}
	PressAt(TEXT("BSCamPressPlate"), Button, BestAbsolute, FString::Printf(TEXT("%.0f %.0f of the picture, on the name plate of %s, %.0f cm away"), BestPixel.X, BestPixel.Y, *Best->GetName(), FMath::Sqrt(BestDistance)));
}

void UBSCameraCheats::BSCamPressSeat(FName Button, FName Seat)
{
	const APlayerController* Controller = GetController(TEXT("BSCamPressSeat"));
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Controller || !Quests)
	{
		return;
	}
	const FBSQuestSeat* Found = Quests->GetSeats().FindByPredicate([Seat](const FBSQuestSeat& Each) { return Each.Id == Seat; });
	FVector2D At;
	FVector2f Absolute;
	if (!Found || !Controller->ProjectWorldLocationToScreen(Found->Middle + FVector(0.0, 0.0, 50.0), At) || !PictureToAbsolute(static_cast<float>(At.X), static_cast<float>(At.Y), Absolute))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPressSeat: no seat '%s' in the picture"), *Seat.ToString());
		return;
	}
	PressAt(TEXT("BSCamPressSeat"), Button, Absolute, FString::Printf(TEXT("%.0f %.0f of the picture, on the seat %s"), At.X, At.Y, *Seat.ToString()));
}

void UBSCameraCheats::BSCamPressPart(FName Button, FName Part, float ShareX, float ShareY)
{
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Interface || !Interface->GetRoot().IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPressPart: no interface"));
		return;
	}
	TArray<SBSHudRoot::FPartRect> Rects;
	Interface->GetRoot()->GetPartRects(Rects);
	const SBSHudRoot::FPartRect* Found = Rects.FindByPredicate([Part](const SBSHudRoot::FPartRect& Each) { return Each.Part == Part; });
	if (!Found || !Found->bVisible)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPressPart: the interface shows no part '%s'"), *Part.ToString());
		return;
	}
	const FVector2f Pixel = Found->Sheet.Min + Found->Sheet.GetSize() * FVector2f(ShareX, ShareY);
	PressAt(TEXT("BSCamPressPart"), Button, Interface->GetRoot()->PictureToAbsolute(Pixel),
		FString::Printf(TEXT("%.2f, %.2f of the %s (%.0f %.0f of the picture)"), ShareX, ShareY, *Part.ToString(), Pixel.X, Pixel.Y));
}

void UBSCameraCheats::BSCamRelease(FName Button)
{
	const int32 Index = ButtonIndex(Button);
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (Index == INDEX_NONE || !Client || !Client->Viewport || !Presses[Index].bDown)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamRelease: the %s button is not down"), *Button.ToString());
		return;
	}
	FPress& Press = Presses[Index];
	const FKey& Key = ButtonKey(Index);
	Press.bDown = false;
	if (Press.bWorld)
	{
		KeepPointer(Press.Absolute);
		const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
		Client->InputKey(FInputKeyEventArgs(Client->Viewport, Device, Key, IE_Released, 1.f, false, 0u));
	}
	else if (const TSharedPtr<SWidget> Widget = Press.Widget.Pin())
	{
		TSet<FKey> Held;
		for (int32 Other = 0; Other < 2; ++Other)
		{
			if (Presses[Other].bDown)
			{
				Held.Add(ButtonKey(Other));
			}
		}
		Widget->OnMouseButtonUp(Press.Geometry, FPointerEvent(FSlateApplicationBase::CursorPointerIndex, Press.Absolute, Press.Absolute, Held, Key, 0.f, FModifierKeysState()));
	}
	// The hand let it go: what Slate tells the watch of a real release.
	FBSMouseWatch::NoteRelease(Key);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamRelease: %s (%s had the press)"), *Button.ToString(), Press.bWorld ? TEXT("the game") : TEXT("the interface"));
}

void UBSCameraCheats::BSCamRePress(FName Button)
{
	const int32 Index = ButtonIndex(Button);
	if (Index == INDEX_NONE || !Presses[Index].bDown || !Presses[Index].bWorld)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamRePress: the game does not have the %s button"), *Button.ToString());
		return;
	}
	const FVector2f At = Presses[Index].Absolute;
	BSCamRelease(Button);
	PressAt(TEXT("BSCamRePress"), Button, At, TEXT("the same point, in the frame of its release"));
}

void UBSCameraCheats::BSCamLetGo()
{
	if (APlayerController* Controller = GetController(TEXT("BSCamLetGo")))
	{
		Controller->FlushPressedKeys();
		Presses[0].bDown = false;
		Presses[1].bDown = false;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamLetGo: the engine lets every key and button go (no release from the hand)"));
	}
}

void UBSCameraCheats::BSCamNoteRelease(FName Button)
{
	const FString Name = Button.ToString();
	const FKey Key = Name == TEXT("left") ? EKeys::LeftMouseButton : (Name == TEXT("right") ? EKeys::RightMouseButton : EKeys::MiddleMouseButton);
	FBSMouseWatch::NoteRelease(Key);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamNoteRelease: the watch is told of a release of %s from the hand; the game had no such press"), *Key.ToString());
}

void UBSCameraCheats::BSCamLoseCaptureAtPress()
{
	bLoseCaptureAtPress = true;
	if (!LoseCaptureHandle.IsValid())
	{
		LoseCaptureHandle = FWorldDelegates::OnWorldTickStart.AddUObject(this, &UBSCameraCheats::OnTickLoseCapture);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamLoseCaptureAtPress: armed for the next real press on the picture"));
}

void UBSCameraCheats::OnTickLoseCapture(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (bLoseCaptureAtPress && World == GetWorld() && FSlateApplication::IsInitialized())
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const bool bButton = Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton) || Slate.GetPressedMouseButtons().Contains(EKeys::RightMouseButton);
		const FString Before = FBSMouseWatch::WhoHoldsTheMouse(Slate);
		if (bButton && Before == TEXT("the game's picture"))
		{
			bLoseCaptureAtPress = false;
			Slate.ReleaseAllPointerCapture();
			const IBSPlayerKeys* Controller = KeysOf(GetPlayerController());
			UE_LOG(LogBrokenSky, Display, TEXT("BSCamLoseCaptureAtPress: Slate lets the mouse's capture go at the start of the world's tick after the press (it was held by %s, now by %s; mouse buttons down in Slate: %d; the camera has seen the hold: %s)"),
				*Before, *FBSMouseWatch::WhoHoldsTheMouse(Slate), Slate.GetPressedMouseButtons().Num(),
				(Controller && (Controller->GetPlayCamera().IsLeftHeld() || Controller->GetPlayCamera().IsRightHeld())) ? TEXT("yes") : TEXT("not yet"));
		}
	}
	if (!bLoseCaptureAtPress && LoseCaptureHandle.IsValid())
	{
		FWorldDelegates::OnWorldTickStart.Remove(LoseCaptureHandle);
		LoseCaptureHandle.Reset();
	}
}

void UBSCameraCheats::BSCamProbe(int32 BySize, float OutSpeed)
{
	UBSCameraSettings* Settings = GetMutableDefault<UBSCameraSettings>();
	Settings->bProbeBySize = BySize != 0;
	if (OutSpeed >= 0.f)
	{
		Settings->ProbeOutSpeed = OutSpeed;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamProbe: %s; the camera goes back out %s (%.0f cm a second)"),
		Settings->bProbeBySize ? TEXT("the arm's probe goes through poles, low things and thin low panels") : TEXT("everything on the Camera channel pulls the camera (the engine's own arm)"),
		Settings->ProbeOutSpeed > 0.f ? TEXT("at a speed") : TEXT("at once"), Settings->ProbeOutSpeed);
}

void UBSCameraCheats::BSCamThing(FName Kind, float Forward, float Right)
{
	const ACharacter* Hero = GetHero(TEXT("BSCamThing"));
	UWorld* World = GetWorld();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Hero || !World || !Cube)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamThing: no hero, or the engine's cube is not there"));
		return;
	}
	// Along his heading, across it, up: centimetres.
	const FString Name = Kind.ToString();
	const FVector Size = Name == TEXT("post") ? FVector(20., 20., 250.) : (Name == TEXT("rail") ? FVector(400., 10., 200.)
		: (Name == TEXT("crate") ? FVector(150., 150., 125.) : (Name == TEXT("wall") ? FVector(400., 50., 300.)
		: (Name == TEXT("trunk") ? FVector(150., 150., 600.) : FVector::ZeroVector))));
	if (Size.IsZero())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamThing: want post, rail, crate, wall or trunk"));
		return;
	}
	const FRotator Heading(0., Hero->GetActorRotation().Yaw, 0.);
	FVector At = Hero->GetActorLocation() + Heading.RotateVector(FVector(Forward, Right, 0.));
	FHitResult Ground;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSCamThing), false, Hero);
	if (World->LineTraceSingleByChannel(Ground, At + FVector(0., 0., 300.), At - FVector(0., 0., 2000.), ECC_WorldStatic, Params))
	{
		At.Z = Ground.Location.Z;
	}
	At.Z += 0.5 * Size.Z;
	AStaticMeshActor* Thing = World->SpawnActor<AStaticMeshActor>(At, Heading);
	if (!Thing)
	{
		return;
	}
	UStaticMeshComponent* Mesh = Thing->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetWorldScale3D(Size / 100.);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Things.Add(Thing);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamThing: a %s (%.0f x %.0f x %.0f cm, the engine's cube with its own box as collision, BlockAll) %.0f cm ahead of him and %.0f to his right"),
		*Name, Size.X, Size.Y, Size.Z, Forward, Right);
}

void UBSCameraCheats::BSCamThingsClear()
{
	for (const TWeakObjectPtr<AActor>& Thing : Things)
	{
		if (Thing.IsValid())
		{
			Thing->Destroy();
		}
	}
	Things.Reset();
}

void UBSCameraCheats::KeepPointer(const FVector2f& Absolute)
{
	PointerAt = Absolute;
	PointerTicks = 4;
	TellPointer();
	if (!PointerHandle.IsValid())
	{
		PointerHandle = FWorldDelegates::OnWorldTickStart.AddUObject(this, &UBSCameraCheats::OnWorldTickStart);
	}
}

void UBSCameraCheats::TellPointer() const
{
	const UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (const TSharedPtr<SViewport> Picture = Client ? Client->GetGameViewportWidget() : nullptr)
	{
		const FPointerEvent Move(FSlateApplicationBase::CursorPointerIndex, PointerAt, PointerAt, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
		Picture->OnMouseMove(Picture->GetTickSpaceGeometry(), Move);
	}
}

void UBSCameraCheats::OnWorldTickStart(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (PointerTicks > 0 && World == GetWorld())
	{
		--PointerTicks;
		TellPointer();
	}
	if (PointerTicks <= 0 && PointerHandle.IsValid())
	{
		FWorldDelegates::OnWorldTickStart.Remove(PointerHandle);
		PointerHandle.Reset();
	}
}

void UBSCameraCheats::BSCamBehind(float Pitch, float YawOffset)
{
	APlayerController* Controller = GetController(TEXT("BSCamBehind"));
	const ACharacter* Hero = GetHero(TEXT("BSCamBehind"));
	if (Controller && Hero)
	{
		Controller->SetControlRotation(FRotator(Pitch, Hero->GetActorRotation().Yaw + YawOffset, 0.f));
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamBehind: the camera is behind him (yaw %.1f, %+.1f from his heading, pitch %.1f)"), Hero->GetActorRotation().Yaw + YawOffset, YawOffset, Pitch);
	}
}

void UBSCameraCheats::BSCamPlace(const FString& Action, float Tolerance, const FString& Label)
{
	if (Action != TEXT("mark") && Action != TEXT("expect") && Action != TEXT("expect_open") && Action != TEXT("differ") && Action != TEXT("results"))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace: no action '%s' (mark, expect, expect_open, differ, results)"), *Action);
		return;
	}
	if (Action == TEXT("results"))
	{
		const int32 Want = FMath::RoundToInt32(Tolerance);
		if (PlaceHandle.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace results %s: NO (the reading %s %s is still waiting to settle)"), *Label, *PlaceAction, *PlaceLabel);
		}
		else if (PlaceFinished != Want || PlaceYes != Want)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace results %s: NO (%d readings finished since the mark, %d said yes; %d were wanted)"), *Label, PlaceFinished, PlaceYes, Want);
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSCamPlace results %s: yes (all %d readings since the mark finished and said yes)"), *Label, Want);
		}
		return;
	}
	if (Action != TEXT("mark") && !bPlaceMarked)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace %s %s: NO (no mark was made, or it did not settle: BSCamPlace mark first)"), *Action, *Label);
		return;
	}
	FPlaceReading Now;
	if (!GetHero(TEXT("BSCamPlace")) || !ReadPlace(Now))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace %s %s: NO (the player's hero has no camera)"), *Action, *Label);
		return;
	}
	if (PlaceHandle.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace %s %s: NO (the reading %s %s had not settled yet; it is given up)"), *Action, *Label, *PlaceAction, *PlaceLabel);
		FWorldDelegates::OnWorldTickStart.Remove(PlaceHandle);
		PlaceHandle.Reset();
	}
	PlaceAction = Action;
	PlaceLabel = Label;
	PlaceTolerance = FMath::Max(Tolerance, 0.f);
	PlaceAsked = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	PlaceStillFrames = 0;
	PlaceLast = Now;
	bPlaceHasLast = true;
	PlaceHandle = FWorldDelegates::OnWorldTickStart.AddUObject(this, &UBSCameraCheats::OnTickPlace);
}

bool UBSCameraCheats::ReadPlace(FPlaceReading& Out) const
{
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	const USpringArmComponent* Boom = Hero ? Hero->FindComponentByClass<USpringArmComponent>() : nullptr;
	const UCameraComponent* Eye = Hero ? Hero->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Boom || !Eye)
	{
		return false;
	}
	const UBSCameraBoom* Probe = Hero->FindComponentByClass<UBSCameraBoom>();
	const FTransform Body = Hero->GetActorTransform();
	Out.Unpulled = Body.InverseTransformPosition(Boom->GetUnfixedCameraPosition());
	Out.Seen = Body.InverseTransformPosition(Eye->GetComponentLocation());
	Out.Arm = Boom->TargetArmLength;
	Out.Pivot = static_cast<float>(Boom->GetRelativeLocation().Z);
	Out.Pull = Probe ? Probe->GetPull() : 0.f;
	Out.Speed = static_cast<float>(Hero->GetVelocity().Size());
	Out.Yaw = FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw - Hero->GetActorRotation().Yaw);
	Out.Pitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);
	// What the player really sees from: the camera manager's view, which is what the screen shows.
	if (const APlayerCameraManager* Manager = Controller->PlayerCameraManager)
	{
		Out.View = Body.InverseTransformPosition(Manager->GetCameraLocation());
		Out.ViewYaw = FRotator::NormalizeAxis(Manager->GetCameraRotation().Yaw - Hero->GetActorRotation().Yaw);
		Out.ViewPitch = FRotator::NormalizeAxis(Manager->GetCameraRotation().Pitch);
	}
	else
	{
		Out.View = Out.Seen;
		Out.ViewYaw = Out.Yaw;
		Out.ViewPitch = Out.Pitch;
	}
	const UBSMountComponent* Mount = Hero->FindComponentByClass<UBSMountComponent>();
	Out.bOnFoot = !Mount || Mount->GetState() == EBSMountState::OnFoot;
	Out.bSeated = Mount && Mount->GetState() == EBSMountState::Mounted;
	return true;
}

void UBSCameraCheats::OnTickPlace(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || !PlaceHandle.IsValid())
	{
		return;
	}
	const double Waited = World->GetTimeSeconds() - PlaceAsked;
	FPlaceReading Now;
	if (!ReadPlace(Now))
	{
		FWorldDelegates::OnWorldTickStart.Remove(PlaceHandle);
		PlaceHandle.Reset();
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace %s %s: NO (the player's hero or his camera is gone)"), *PlaceAction, *PlaceLabel);
		return;
	}
	// Settled: he stands still, and nothing of the reading moved more than PlaceSettleMove since the last frame.
	const UBSCameraSettings* Settings = GetDefault<UBSCameraSettings>();
	const double Moved = FMath::Max(FMath::Max((Now.Unpulled - PlaceLast.Unpulled).Size(), FMath::Max((Now.Seen - PlaceLast.Seen).Size(), (Now.View - PlaceLast.View).Size())),
		static_cast<double>(FMath::Max(FMath::Abs(Now.Arm - PlaceLast.Arm), FMath::Abs(Now.Pivot - PlaceLast.Pivot))));
	// A reading of the mount's camera (differ) waits until he sits in the saddle: while he gets on, the hero still has
	// the walker's camera (it changes when the mount's state says mounted), and a fixed wait after the call is a guess.
	const bool bWaitsForSaddle = PlaceAction == TEXT("differ") && !Now.bSeated;
	PlaceStillFrames = (bPlaceHasLast && !bWaitsForSaddle && Moved < Settings->PlaceSettleMove && Now.Speed < Settings->PlaceSettleSpeed) ? PlaceStillFrames + 1 : 0;
	PlaceLast = Now;
	bPlaceHasLast = true;
	if (PlaceStillFrames >= Settings->PlaceSettleFrames)
	{
		FinishPlace(true, Waited);
	}
	else if (Waited > Settings->PlaceTimeoutSeconds)
	{
		FinishPlace(false, Waited);
	}
}

void UBSCameraCheats::FinishPlace(bool bSettled, double Waited)
{
	FWorldDelegates::OnWorldTickStart.Remove(PlaceHandle);
	PlaceHandle.Reset();
	const FPlaceReading& Now = PlaceLast;
	const FString Reading = FString::Printf(TEXT("the boom's end at forward %.2f right %.2f up %.2f cm from his middle, the camera itself at %.2f %.2f %.2f (the probe pulls it in %.1f cm), the boom %.2f cm long, its pivot %.2f cm over his middle, the camera %.1f degrees round from his heading at pitch %.1f, he moves %.1f cm/s; %s after %.2f s"),
		Now.Unpulled.X, Now.Unpulled.Y, Now.Unpulled.Z, Now.Seen.X, Now.Seen.Y, Now.Seen.Z, Now.Pull, Now.Arm, Now.Pivot, Now.Yaw, Now.Pitch, Now.Speed,
		bSettled ? TEXT("settled") : TEXT("NOT settled"), Waited);
	const UBSCameraSettings* Settings = GetDefault<UBSCameraSettings>();
	if (PlaceAction == TEXT("mark"))
	{
		if (!bSettled)
		{
			// Not a baseline: every reading after it would be compared with a camera still on its way.
			UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace mark %s: NO (%s); not kept, there is no mark"), *PlaceLabel, *Reading);
			bPlaceMarked = false;
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamPlace mark %s: %s; the player's view at forward %.2f right %.2f up %.2f, turned %.1f at pitch %.1f, %s"), *PlaceLabel, *Reading,
			Now.View.X, Now.View.Y, Now.View.Z, Now.ViewYaw, Now.ViewPitch, Now.bOnFoot ? TEXT("on foot") : TEXT("NOT on foot"));
		PlaceMark = Now;
		PlaceMarkLabel = PlaceLabel;
		bPlaceMarked = true;
		PlaceFinished = 0;
		PlaceYes = 0;
		return;
	}
	const FPlaceReading& Was = PlaceMark;
	const float EndApart = static_cast<float>((Now.Unpulled - Was.Unpulled).Size());
	const float SeenApart = static_cast<float>((Now.Seen - Was.Seen).Size());
	const float ViewApart = static_cast<float>((Now.View - Was.View).Size());
	const float TurnApart = FMath::Max(FMath::Abs(FRotator::NormalizeAxis(Now.ViewYaw - Was.ViewYaw)), FMath::Abs(FRotator::NormalizeAxis(Now.ViewPitch - Was.ViewPitch)));
	const float ArmApart = FMath::Abs(Now.Arm - Was.Arm);
	const float PivotApart = FMath::Abs(Now.Pivot - Was.Pivot);
	const bool bPulled = Now.Pull >= Settings->PlacePullCounts || Was.Pull >= Settings->PlacePullCounts;
	const bool bOpen = PlaceAction == TEXT("expect_open");
	bool bYes = false;
	FString Why;
	if (PlaceAction == TEXT("differ"))
	{
		// While he rides: the mount's camera must really be another (the boom's end or its length moved).
		bYes = bSettled && Now.bSeated && (EndApart > PlaceTolerance || ArmApart > PlaceTolerance);
		Why = bYes ? FString() : !Now.bSeated ? FString::Printf(TEXT("he was not in the saddle within %.0f s"), Settings->PlaceTimeoutSeconds)
			: FString(TEXT("the camera is where it was on foot: the ride did not change it"));
	}
	else
	{
		// The camera's real place counts only where the probe pulled it in at neither reading: behind him on a slope or
		// on a bridge something else may stand than at the mark. On open ground (expect_open) a pull is itself a fault,
		// and the player's real view, place and turn, must match too.
		const bool bSeenCounts = !bPulled;
		bYes = bSettled && EndApart <= PlaceTolerance && ArmApart <= PlaceTolerance && PivotApart <= PlaceTolerance && (!bSeenCounts || SeenApart <= PlaceTolerance);
		if (bOpen)
		{
			bYes = bYes && !bPulled && Now.bOnFoot && ViewApart <= PlaceTolerance && TurnApart <= Settings->PlaceTurnTolerance;
		}
		Why = !bSettled ? FString(TEXT("not settled"))
			: bOpen && !Now.bOnFoot ? FString(TEXT("he is not on foot"))
			: bOpen && bPulled ? FString(TEXT("the probe pulled the camera in on open ground"))
			: bOpen && TurnApart > Settings->PlaceTurnTolerance ? FString::Printf(TEXT("the view is turned %.2f degrees from the mark's"), TurnApart)
			: FString();
	}
	const FString Detail = FString::Printf(TEXT("from the mark %s: the boom's end %.2f cm, the camera itself %.2f cm%s, the player's view %.2f cm and %.2f degrees, the boom's length %.2f cm, the pivot %.2f cm (up %+.2f cm), %s; now %s"),
		*PlaceMarkLabel, EndApart, SeenApart, bPulled && !bOpen ? TEXT(" (not counted: the probe pulled it in)") : TEXT(""), ViewApart, TurnApart, ArmApart, PivotApart,
		Now.Unpulled.Z - Was.Unpulled.Z, Now.bOnFoot ? TEXT("on foot") : TEXT("not on foot"), *Reading);
	++PlaceFinished;
	PlaceYes += bYes ? 1 : 0;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamPlace %s %s %.2f: yes (%s)"), *PlaceAction, *PlaceLabel, PlaceTolerance, *Detail);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamPlace %s %s %.2f: NO (%s%s%s)"), *PlaceAction, *PlaceLabel, PlaceTolerance, *Why, Why.IsEmpty() ? TEXT("") : TEXT("; "), *Detail);
	}
}

void UBSCameraCheats::BSCamSlateDoubleClick(FName Button, float X, float Y)
{
	const int32 Index = ButtonIndex(Button);
	APlayerController* Controller = GetController(TEXT("BSCamSlateDoubleClick"));
	const UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	const TSharedPtr<SViewport> Picture = Client ? Client->GetGameViewportWidget() : nullptr;
	if (Index == INDEX_NONE || !Controller || !Picture.IsValid() || !FSlateApplication::IsInitialized() || SlateButton != INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamSlateDoubleClick: want left or right, a game with a picture, and no such press still down"));
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	SlateNotTried.Reset();
	FVector2f Absolute = FVector2f::ZeroVector;
	bool bOverPicture = false;
	bool bText = false;
	if (Slate.IsActive())
	{
		// The viewport will take the real mouse and put the pointer back where the press was: so press where it is.
		Absolute = FVector2f(Slate.GetCursorPos());
		FBSMouseWatch::WhatIsUnder(Slate, Absolute, 0, bOverPicture, bText);
		if (!bOverPicture)
		{
			SlateNotTried = TEXT("the game's window is the machine's active one and the real pointer is not over its picture: a press through Slate would move the real pointer");
		}
	}
	else if (!PicturePoint(TEXT("BSCamSlateDoubleClick"), X, Y, Absolute))
	{
		SlateNotTried = TEXT("no picture point");
	}
	if (!SlateNotTried.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamSlateDoubleClick: NOT TRIED: %s"), *SlateNotTried);
		return;
	}
	// A press that is made is a test's (one that was not tried leaves the game's mouse a hand's).
	KeysOf(Controller)->GetPlayCamera().bTestMouse = true;
	const FString Under = FBSMouseWatch::WhatIsUnder(Slate, Absolute, 0, bOverPicture, bText);
	const FKey& Key = ButtonKey(Index);
	SlateButton = Index;
	SlateAt = Absolute;
	SlateWatchCount = FBSMouseWatch::GetDoubleClicksAsPresses();
	const TSharedPtr<SWindow> Window = Slate.FindWidgetWindow(Picture.ToSharedRef());
	const FPointerEvent Event(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>({ Key }), Key, 0.f, FModifierKeysState());
	TSharedPtr<FGenericWindow> Native;
	if (Window.IsValid())
	{
		Native = Window->GetNativeWindow();
	}
	const bool bHandled = Slate.ProcessMouseButtonDoubleClickEvent(Native, Event);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamSlateDoubleClick: %s at %.0f %.0f of the screen, on %s (%s), through Slate's own entry; the window is %s the active one; the watch handed it on as a press: %s; somebody took it: %s; the mouse is held by %s"),
		*Button.ToString(), Absolute.X, Absolute.Y, *Under, bOverPicture ? TEXT("over the game's picture") : TEXT("NOT over the game's picture"), Slate.IsActive() ? TEXT("") : TEXT("not"),
		FBSMouseWatch::GetDoubleClicksAsPresses() > SlateWatchCount ? TEXT("yes") : TEXT("NO"), bHandled ? TEXT("yes") : TEXT("no"), *FBSMouseWatch::WhoHoldsTheMouse(Slate));
}

void UBSCameraCheats::BSCamSlateRelease(FName Button)
{
	const int32 Index = ButtonIndex(Button);
	if (!SlateNotTried.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamSlateRelease: not tried (no press was made)"));
		return;
	}
	if (Index == INDEX_NONE || Index != SlateButton || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamSlateRelease: BSCamSlateDoubleClick has not pressed the %s button"), *Button.ToString());
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const FKey& Key = ButtonKey(Index);
	SlateButton = INDEX_NONE;
	Slate.ProcessMouseButtonUpEvent(FPointerEvent(FSlateApplicationBase::CursorPointerIndex, SlateAt, SlateAt, TSet<FKey>(), Key, 0.f, FModifierKeysState()));
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamSlateRelease: %s, through Slate's own entry; the mouse is held by %s"), *Button.ToString(), *FBSMouseWatch::WhoHoldsTheMouse(Slate));
}

void UBSCameraCheats::BSCamDrag(float Yaw, float Pitch, float Seconds)
{
	APlayerController* Controller = GetController(TEXT("BSCamDrag"));
	if (!Controller)
	{
		return;
	}
	const float DegreesACount = KeysOf(Controller)->GetCameraDegreesACount();
	KeysOf(Controller)->BeginCameraTestDrag(FVector2f(Yaw, Pitch), Seconds);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamDrag: the mouse goes right and up until it has turned the camera %.0f and %.0f degrees, over %.2f s: about %.0f and %.0f counts (%.3f degrees a count)"),
		Yaw, Pitch, Seconds, Yaw / DegreesACount, Pitch / DegreesACount, DegreesACount);
}

void UBSCameraCheats::BSCamDragPixels(float X, float Y, float Seconds)
{
	if (APlayerController* Controller = GetController(TEXT("BSCamDragPixels")))
	{
		KeysOf(Controller)->GetPlayCamera().BeginTestDragCounts(FVector2f(X, Y), Seconds);
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamDragPixels: the mouse goes %.0f counts right and %.0f up over %.2f s"), X, Y, Seconds);
	}
}

void UBSCameraCheats::BSCamWheel(int32 Notches)
{
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (!Client || !Client->Viewport)
	{
		return;
	}
	const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
	const FKey Key = Notches < 0 ? EKeys::MouseScrollDown : EKeys::MouseScrollUp;
	for (int32 Notch = 0; Notch < FMath::Abs(Notches); ++Notch)
	{
		Client->InputKey(FInputKeyEventArgs(Client->Viewport, Device, Key, IE_Pressed, 1.f, false, 0u));
		Client->InputKey(FInputKeyEventArgs(Client->Viewport, Device, Key, IE_Released, 1.f, false, 0u));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamWheel: %d notches %s"), FMath::Abs(Notches), Notches < 0 ? TEXT("back (out)") : TEXT("forward (in)"));
}

void UBSCameraCheats::BSCamMark()
{
	APlayerController* Controller = GetController(TEXT("BSCamMark"));
	const ACharacter* Hero = GetHero(TEXT("BSCamMark"));
	if (!Controller || !Hero)
	{
		return;
	}
	MarkBodyYaw = Hero->GetActorRotation().Yaw;
	MarkCameraYaw = FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw);
	MarkCameraPitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);
	MarkLocation = Hero->GetActorLocation();
	KeysOf(Controller)->GetPlayCamera().ResetTrace();
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamMark: his heading %.1f, the camera's yaw %.1f and pitch %.1f"), MarkBodyYaw, MarkCameraYaw, MarkCameraPitch);
}

void UBSCameraCheats::BSCamUntarget()
{
	if (const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this))
	{
		if (UBSCombatComponent* Player = Combat->GetPlayerCombat())
		{
			Player->ClearTarget();
		}
	}
	if (UBSUISubsystem* Interface = UBSUISubsystem::Get(this))
	{
		Interface->SetTarget(nullptr);
	}
}

void UBSCameraCheats::BSCamExpect(const FString& What, const FString& A, const FString& B)
{
	APlayerController* Controller = GetController(TEXT("BSCamExpect"));
	const ACharacter* Hero = GetHero(TEXT("BSCamExpect"));
	if (!Controller || !Hero)
	{
		return;
	}
	const FBSPlayCamera& Camera = KeysOf(Controller)->GetPlayCamera();
	const float Body = Hero->GetActorRotation().Yaw;
	const float CameraYaw = FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw);
	const float CameraPitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);
	const float First = FCString::Atof(*A);
	const float Second = FCString::Atof(*B);
	bool bKnown = true;
	bool bYes = false;
	FString Detail;

	if (What == TEXT("offset_near"))
	{
		const float Offset = Apart(CameraYaw, Body);
		bYes = FMath::Abs(Offset - First) <= Second;
		Detail = FString::Printf(TEXT("the camera's heading %.1f is %.1f degrees round from his %.1f%s"), CameraYaw, Offset, Body,
			Offset > 150.f ? TEXT(": it looks at his face") : (Offset < 30.f ? TEXT(": it is behind him") : TEXT(": it is at his side")));
	}
	else if (What == TEXT("heading_near"))
	{
		bYes = Apart(Body, First) <= Second;
		Detail = FString::Printf(TEXT("his heading is %.1f"), Body);
	}
	else if (What == TEXT("heading_kept"))
	{
		bYes = Apart(Body, MarkBodyYaw) <= First;
		Detail = FString::Printf(TEXT("his heading is %.1f, it was %.1f"), Body, MarkBodyYaw);
	}
	else if (What == TEXT("camera_kept"))
	{
		bYes = Apart(CameraYaw, MarkCameraYaw) <= First && Apart(CameraPitch, MarkCameraPitch) <= First;
		Detail = FString::Printf(TEXT("the camera's yaw %.1f and pitch %.1f, they were %.1f and %.1f"), CameraYaw, CameraPitch, MarkCameraYaw, MarkCameraPitch);
	}
	else if (What == TEXT("camera_moved"))
	{
		bYes = Apart(CameraYaw, MarkCameraYaw) >= First;
		Detail = FString::Printf(TEXT("the camera's yaw %.1f, it was %.1f"), CameraYaw, MarkCameraYaw);
	}
	else if (What == TEXT("runs_own_way"))
	{
		const FVector Velocity = Hero->GetVelocity();
		const float Speed = static_cast<float>(Velocity.Size2D());
		const float Way = Speed > 1.f ? static_cast<float>(Velocity.Rotation().Yaw) : Body;
		bYes = Speed > 100.f && Apart(Way, Body) <= First && Apart(Body, MarkBodyYaw) <= First;
		Detail = FString::Printf(TEXT("he moves at %.0f cm/s towards %.1f, his heading is %.1f and was %.1f; the camera's is %.1f"), Speed, Way, Body, MarkBodyYaw, CameraYaw);
	}
	else if (What == TEXT("heading_at_camera"))
	{
		bYes = Apart(Body, CameraYaw) <= First;
		Detail = FString::Printf(TEXT("his heading %.1f, the camera's %.1f"), Body, CameraYaw);
	}
	else if (What == TEXT("pitch_near"))
	{
		bYes = FMath::Abs(CameraPitch - First) <= Second;
		Detail = FString::Printf(TEXT("the camera's pitch is %.1f"), CameraPitch);
	}
	else if (What == TEXT("boom_near"))
	{
		const float Length = Hero->FindComponentByClass<USpringArmComponent>()->TargetArmLength;
		bYes = FMath::Abs(Length - First) <= Second;
		Detail = FString::Printf(TEXT("the camera's boom is %.0f cm long"), Length);
	}
	else if (What == TEXT("steered"))
	{
		const bool bSteered = Camera.Trace.SteerBeganAfter >= 0.f;
		bYes = bSteered == (First != 0.f);
		Detail = bSteered ? FString::Printf(TEXT("the last right press steered, from %.2f s after it"), Camera.Trace.SteerBeganAfter) : FString(TEXT("the last right press never steered"));
	}
	else if (What == TEXT("steer_began"))
	{
		bYes = Camera.Trace.SteerBeganAfter >= First && Camera.Trace.SteerBeganAfter <= Second;
		Detail = Camera.Trace.SteerBeganAfter < 0.f ? FString(TEXT("the last right press never steered")) : FString::Printf(TEXT("steering began %.2f s after the right press"), Camera.Trace.SteerBeganAfter);
	}
	else if (What == TEXT("steer_seconds"))
	{
		bYes = Camera.Trace.SteerSeconds >= First && Camera.Trace.SteerSeconds <= Second;
		Detail = Camera.Trace.SteerSeconds < 0.f
			? FString::Printf(TEXT("his body has not come to the camera's heading since the right press (it was %.0f degrees away, it is %.0f)"), Camera.Trace.SteerFrom, Apart(Body, CameraYaw))
			: FString::Printf(TEXT("his body came the %.0f degrees to the camera's heading in %.2f s after the right press, steered at %.0f degrees a second"), Camera.Trace.SteerFrom, Camera.Trace.SteerSeconds, Camera.Trace.SteerRate);
	}
	else if (What == TEXT("steer_rate_own"))
	{
		// The rate the last right press was steered at, against this mount's own numbers.
		const UBSMountComponent* Mount = Hero->FindComponentByClass<UBSMountComponent>();
		const UBSCameraSettings* Settings = UBSCameraSettings::Get();
		if (Mount->HasMount())
		{
			const FBSMountSpec& Spec = Mount->GetSpec();
			const float ByKeys = KeysOf(Controller)->GetKeyTurnRate() * Spec.TurnRateShare * Settings->MountSteerOverKeys;
			const float Own = Spec.TurnSmoothing > 0.f ? FMath::Min(ByKeys, Spec.TurnSmoothing) : ByKeys;
			bYes = Camera.Trace.SteerRate > 0.f && FMath::Abs(Camera.Trace.SteerRate - Own) <= First;
			Detail = FString::Printf(TEXT("the %s was steered at %.0f degrees a second; its own rate is %.0f: the keys' %.0f x its share %.2f x %.1f, never above its body's %.0f"),
				*Spec.Id.ToString(), Camera.Trace.SteerRate, Own, KeysOf(Controller)->GetKeyTurnRate(), Spec.TurnRateShare, Settings->MountSteerOverKeys, Spec.TurnSmoothing);
		}
		else
		{
			Detail = TEXT("he rides nothing");
		}
	}
	else if (What == TEXT("slate_double") || What == TEXT("slate_released"))
	{
		if (!SlateNotTried.IsEmpty())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSCamExpect %s: not tried (%s)"), *What, *SlateNotTried);
			return;
		}
		const bool bHeld = A == TEXT("right") ? Camera.IsRightHeld() : Camera.IsLeftHeld();
		const int32 HandedOn = FBSMouseWatch::GetDoubleClicksAsPresses() - SlateWatchCount;
		bYes = What == TEXT("slate_double") ? (bHeld && HandedOn == 1) : !bHeld;
		Detail = FString::Printf(TEXT("the watch handed %d double click on as a press; the game has the %s button %s"), HandedOn, *A, bHeld ? TEXT("held") : TEXT("up"));
	}
	else if (What == TEXT("frame_turn_under"))
	{
		bYes = Camera.Trace.PeakFrameTurn <= First;
		Detail = FString::Printf(TEXT("the most the mouse turned the camera in one frame since the mark is %.1f degrees"), Camera.Trace.PeakFrameTurn);
	}
	else if (What == TEXT("peak_turn_under") || What == TEXT("peak_turn_over"))
	{
		bYes = What == TEXT("peak_turn_under") ? Camera.Trace.PeakBodyRate <= First : Camera.Trace.PeakBodyRate >= First;
		Detail = FString::Printf(TEXT("the fastest his body turned since the mark is %.0f degrees a second"), Camera.Trace.PeakBodyRate);
	}
	else if (What == TEXT("peak_bend_over"))
	{
		bYes = Camera.Trace.PeakBend >= First;
		Detail = FString::Printf(TEXT("the most %s since the mark is %.2f of the full one"), Hero->FindComponentByClass<UBSGlideComponent>()->IsGliding() ? TEXT("the wing banked")
			: (Hero->FindComponentByClass<UBSMountComponent>()->HasMount() ? TEXT("the mount bent into a turn") : TEXT("he leaned into a turn")), Camera.Trace.PeakBend);
	}
	else if (What == TEXT("target"))
	{
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
		const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
		const UBSCombatComponent* Aimed = Player ? Player->GetTarget() : nullptr;
		const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
		const AActor* Shown = Interface ? Interface->GetTarget() : nullptr;
		const FString Name = Aimed ? Aimed->GetUnitName() : (Shown ? Shown->GetName() : FString(TEXT("none")));
		bYes = A == TEXT("none") ? (!Aimed && !Shown) : ((Aimed || Shown) && (A == TEXT("any") || Name.Contains(A)));
		Detail = FString::Printf(TEXT("the target is %s"), *Name);
	}
	else if (What == TEXT("press"))
	{
		bYes = (A == TEXT("world")) == (LastPressTaker == TEXT("world"));
		Detail = FString::Printf(TEXT("the last press was taken by %s"), LastPressTaker == TEXT("world") ? TEXT("the game") : *LastPressTaker);
	}
	else if (What == TEXT("took_mouse"))
	{
		bYes = Camera.TookMouse() == (First != 0.f);
		Detail = Camera.TookMouse() ? FString(TEXT("the game itself holds the mouse for this press")) : FString(TEXT("the game does not hold the mouse itself"));
	}
	else if (What == TEXT("hold_forgotten"))
	{
		bYes = Camera.Trace.HoldsCancelled >= FMath::RoundToInt32(First) && !Camera.IsLeftHeld() && !Camera.IsRightHeld() && !Camera.IsSteering() && !Camera.TookMouse();
		Detail = FString::Printf(TEXT("%d holds were cancelled since the mark; now left %d, right %d, steering %d, the game holds the mouse itself %d; the engine has the left button %s"),
			Camera.Trace.HoldsCancelled, Camera.IsLeftHeld() ? 1 : 0, Camera.IsRightHeld() ? 1 : 0, Camera.IsSteering() ? 1 : 0, Camera.TookMouse() ? 1 : 0,
			Controller->IsInputKeyDown(EKeys::LeftMouseButton) ? TEXT("down") : TEXT("up"));
	}
	else if (What == TEXT("mode_rule"))
	{
		// Forced, the remote setting, remote, Shipping: the mode.
		const int32 Cases[6][5] = { { -1, 2, 0, 0, 0 }, { -1, 2, 1, 0, 2 }, { -1, 2, 1, 1, 1 }, { 2, 2, 1, 1, 1 }, { 2, 0, 0, 1, 2 }, { 0, 2, 1, 0, 0 } };
		bYes = true;
		for (const int32* Case : Cases)
		{
			const int32 Mode = FBSPlayCamera::ResolveMouseMode(Case[0], Case[1], Case[2] != 0, Case[3] != 0);
			bYes = bYes && Mode == Case[4];
			Detail += FString::Printf(TEXT("%sforced %d, setting %d, %s, %s: mode %d"), Detail.IsEmpty() ? TEXT("") : TEXT("; "), Case[0], Case[1],
				Case[2] ? TEXT("remote") : TEXT("at the machine"), Case[3] ? TEXT("Shipping") : TEXT("Development"), Mode);
		}
	}
	else if (What == TEXT("steering"))
	{
		bYes = Camera.IsSteering() == (First != 0.f);
		Detail = FString::Printf(TEXT("the right button %s"), Camera.IsSteering() ? TEXT("steers") : TEXT("does not steer"));
	}
	else if (What == TEXT("moved_free_over"))
	{
		bYes = Camera.Trace.CountsFree >= First;
		Detail = FString::Printf(TEXT("%.0f counts of mouse movement reached the game with no button held, %.0f with one held"), Camera.Trace.CountsFree, Camera.Trace.CountsHeld);
	}
	else if (What == TEXT("hold_counts"))
	{
		bYes = Camera.GetHoldMovedCounts() >= First && Camera.GetHoldMovedCounts() <= Second;
		Detail = FString::Printf(TEXT("%.1f counts on this hold; left %d, right %d"), Camera.GetHoldMovedCounts(), Camera.IsLeftHeld() ? 1 : 0, Camera.IsRightHeld() ? 1 : 0);
	}
	else if (What == TEXT("pointer_returns"))
	{
		bYes = Camera.Trace.PointerReturns == FMath::RoundToInt32(First);
		Detail = FString::Printf(TEXT("the pointer was put back where a hold began %d times since the mark (a test's press: would have been)"), Camera.Trace.PointerReturns);
	}
	else if (What.StartsWith(TEXT("arm_")))
	{
		const UBSCameraBoom* Boom = Hero->FindComponentByClass<UBSCameraBoom>();
		bKnown = Boom != nullptr;
		if (What == TEXT("arm_pull_under")) { bYes = Camera.Trace.ArmPeakPull <= First; }
		else if (What == TEXT("arm_pull_over")) { bYes = Camera.Trace.ArmPeakPull >= First; }
		else if (What == TEXT("arm_out_under")) { bYes = Camera.Trace.ArmPeakOutRate <= First; }
		else if (What == TEXT("arm_out_over")) { bYes = Camera.Trace.ArmPeakOutRate >= First; }
		else if (What == TEXT("arm_passed_over")) { bYes = Camera.Trace.ArmPassedFrames >= FMath::RoundToInt32(First); }
		else { bKnown = false; }
		if (Boom)
		{
			Detail = FString::Printf(TEXT("since the mark the probe pulled the camera in %.0f cm at the most and let it out at %.0f cm a second at the fastest; it went through something in %d frames (last through %s; last pulled by %s); now %.0f cm in, the arm %.0f cm"),
				Camera.Trace.ArmPeakPull, Camera.Trace.ArmPeakOutRate, Camera.Trace.ArmPassedFrames, *Boom->GetLastPassed().ToString(), *Boom->GetLastPuller().ToString(), Boom->GetPull(), Boom->TargetArmLength);
		}
	}
	else
	{
		bKnown = false;
	}

	if (!bKnown)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamExpect: no check '%s'"), *What);
	}
	else if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamExpect %s %s %s: yes (%s)"), *What, *A, *B, *Detail);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCamExpect %s %s %s: NO (%s)"), *What, *A, *B, *Detail);
	}
}

void UBSCameraCheats::BSCamStatus()
{
	APlayerController* Controller = GetController(TEXT("BSCamStatus"));
	const ACharacter* Hero = GetHero(TEXT("BSCamStatus"));
	if (!Controller || !Hero)
	{
		return;
	}
	const FBSPlayCamera& Camera = KeysOf(Controller)->GetPlayCamera();
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	const TCHAR* Body = Hero->FindComponentByClass<UBSGlideComponent>()->IsGliding() ? TEXT("gliding") : (Hero->FindComponentByClass<UBSMountComponent>()->HasMount() ? TEXT("mounted")
		: (Hero->FindComponentByClass<UBSSwimComponent>()->IsSwimming() ? TEXT("afloat") : TEXT("on foot")));
	UE_LOG(LogBrokenSky, Display,
		TEXT("BSCamStatus %s mouse_mode=%d left=%d right=%d steering=%d steer_rate=%.0f | heading=%.1f facing=%.1f camera_yaw=%.1f camera_pitch=%.1f offset=%.1f speed=%.0f | follow_rate=%.0f after %.1f s | since the mark: peak_turn=%.0f peak_bend=%.2f steer_began=%.2f steer_seconds=%.2f from=%.0f counts_held=%.0f counts_free=%.0f"),
		Body, FBSPlayCamera::MouseMode(), Camera.IsLeftHeld() ? 1 : 0, Camera.IsRightHeld() ? 1 : 0, Camera.IsSteering() ? 1 : 0, KeysOf(Controller)->GetSteerRate(),
		Hero->GetActorRotation().Yaw, Cast<IBSHeroPawn>(Hero)->GetFacingYaw(), FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw), FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch),
		Apart(Controller->GetControlRotation().Yaw, Hero->GetActorRotation().Yaw), Hero->GetVelocity().Size2D(), KeysOf(Controller)->GetCameraFollowRate(), Settings->FollowDelaySeconds,
		Camera.Trace.PeakBodyRate, Camera.Trace.PeakBend, Camera.Trace.SteerBeganAfter, Camera.Trace.SteerSeconds, Camera.Trace.SteerFrom, Camera.Trace.CountsHeld, Camera.Trace.CountsFree);
}

void UBSCameraCheats::BSCamFollow(int32 On)
{
	if (APlayerController* Controller = GetController(TEXT("BSCamFollow")))
	{
		KeysOf(Controller)->SetCameraFollowRate(On != 0 ? UBSCameraSettings::Get()->FollowRate : 0.f);
		UE_LOG(LogBrokenSky, Display, TEXT("BSCamFollow %d: %s"), On, On != 0 ? TEXT("the camera comes back behind a hero who moves with no button held") : TEXT("the camera stays where it was put"));
	}
}

void UBSCameraCheats::BSCamLoseWindow()
{
#if PLATFORM_WINDOWS
	const HWND Shell = ::GetShellWindow();
	const bool bDone = Shell && ::SetForegroundWindow(Shell);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamLoseWindow: the game hands the foreground to the desktop: %s"), bDone ? TEXT("done") : TEXT("Windows refused"));
#endif
}

void UBSCameraCheats::BSCamLoseCapture()
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const FString Before = FBSMouseWatch::WhoHoldsTheMouse(Slate);
	Slate.ReleaseAllPointerCapture();
	UE_LOG(LogBrokenSky, Display, TEXT("BSCamLoseCapture: Slate lets the mouse's capture go (it was held by %s, now by %s; mouse buttons down in Slate: %d)"),
		*Before, *FBSMouseWatch::WhoHoldsTheMouse(Slate), Slate.GetPressedMouseButtons().Num());
}

void UBSCameraCheats::BSCamLog(int32 On)
{
	GetMutableDefault<UBSCameraSettings>()->bLog = On != 0;
}
