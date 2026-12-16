#include "BSPhotoSubsystem.h"
#include "BSSun.h"
#include "BSPhotoCheats.h"
#include "BSPhotoSettings.h"
#include "BSHeroCharacter.h"
#include "BSPlayerKeys.h"
#include "BSUISubsystem.h"
#include "SBSHud.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InputComponent.h"
#include "Components/MeshComponent.h"
#include "ContentStreaming.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HighResScreenshot.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeSubsystem.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
	/** The layers of the HUD that fill the picture and have no group on the layout sheet. */
	const TCHAR* const PhotoLayers[] = { TEXT("world"), TEXT("map"), TEXT("title"), TEXT("pause"), TEXT("tooltip") };

	/** News that is there for seconds: drawn or not, it does not count when "everything is back" is checked. */
	bool IsPassingPart(FName Part)
	{
		static const TSet<FName> Passing = { TEXT("banner"), TEXT("error"), TEXT("toast"), TEXT("help"), TEXT("cast") };
		return Passing.Contains(Part);
	}

	/** The console variables a still sets, and what it sets them to. */
	void StillVariables(TArray<TPair<FString, FString>>& Out)
	{
		const UBSPhotoSettings* Settings = UBSPhotoSettings::Get();
		Out.Add(TPair<FString, FString>(TEXT("r.HighResScreenshotDelay"), FString::FromInt(FMath::Max(Settings->RunUpFrames, 1))));
		Out.Add(TPair<FString, FString>(TEXT("r.ScreenPercentage"), FString::SanitizeFloat(Settings->StillScreenPercentage)));
		Out.Add(TPair<FString, FString>(TEXT("r.Streaming.Boost"), FString::SanitizeFloat(Settings->StreamingBoost)));
		// The engine's still forces every mesh to its finest level of detail. Forced here from the command on, the
		// change of level fades through in the settle time: forced only in the engine's own frames, in which no time
		// passes, the fade stood half done in the picture as a dotted patch (seen in the first still of 21 Nov).
		Out.Add(TPair<FString, FString>(TEXT("r.ForceLOD"), TEXT("0")));
	}
}

UBSPhotoSubsystem* UBSPhotoSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UBSPhotoSubsystem>() : nullptr;
}

bool UBSPhotoSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSPhotoSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	UBSPhotoCheats::RegisterWithCheatManagers();
	if (IsRunningDedicatedServer())
	{
		return;   // online: a dedicated server has no camera and no keys
	}
	BindInput();
}

void UBSPhotoSubsystem::Deinitialize()
{
	RestoreSun();
	if (StillPhase != 0)
	{
		EndStill();
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BindTimer);
		World->GetTimerManager().ClearTimer(FreezeTimer);
	}
	if (APlayerController* Controller = BoundController.Get())
	{
		if (InputComponent)
		{
			Controller->PopInputComponent(InputComponent);
		}
	}
	InputComponent = nullptr;
	Super::Deinitialize();
}

APlayerController* UBSPhotoSubsystem::GetController() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetFirstPlayerController() : nullptr;
}

// ---------------------------------------------------------------------------------------------- the interface

void UBSPhotoSubsystem::BindInput()
{
	UWorld* World = GetWorld();
	if (!World || InputComponent)
	{
		return;
	}
	APlayerController* Controller = World->GetFirstPlayerController();
	if (!Controller)
	{
		// The player's controller comes with the player: look again in half a second.
		World->GetTimerManager().SetTimer(BindTimer, FTimerDelegate::CreateUObject(this, &UBSPhotoSubsystem::BindInput), 0.5f, false);
		return;
	}
	const UBSPhotoSettings* Settings = UBSPhotoSettings::Get();
	// A component of its own on the controller's input: the controller's and the interface's files are not touched.
	InputComponent = NewObject<UInputComponent>(Controller, TEXT("BSPhotoInput"));
	InputComponent->bBlockInput = false;
	// Alt and the key. It works while time stands still, too.
	FInputKeyBinding& Toggle = InputComponent->BindKey(FInputChord(Settings->HideInterfaceKey, false, false, true, false), IE_Pressed, this, &UBSPhotoSubsystem::OnKeyToggle);
	Toggle.bExecuteWhenPaused = true;
	if (Settings->bEscapeShowsInterface)
	{
		FInputKeyBinding& Escape = InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &UBSPhotoSubsystem::OnKeyEscape);
		Escape.bConsumeInput = false;
		Escape.bExecuteWhenPaused = true;
	}
	Controller->PushInputComponent(InputComponent);
	BoundController = Controller;
}

void UBSPhotoSubsystem::OnKeyToggle()
{
	ToggleInterface();
}

void UBSPhotoSubsystem::OnKeyEscape()
{
	if (IsInterfaceHidden())
	{
		SetInterfaceHidden(false);
		return;
	}
	// Shown again by another hand (a test's BSUIShow): the key is everybody's again from the next press.
	bInterfaceHidden = false;
	if (InputComponent)
	{
		for (FInputKeyBinding& Binding : InputComponent->KeyBindings)
		{
			if (Binding.Chord.Key == EKeys::Escape)
			{
				Binding.bConsumeInput = false;
			}
		}
	}
}

bool UBSPhotoSubsystem::IsInterfaceHidden() const
{
	static const FName Tooltip(TEXT("tooltip"));
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	// Hidden here, and still hidden there: the tooltips' layer is drawn in every state of the interface unless
	// its switch "all" is off, so a test that showed everything again (BSUIShow all 1) is not missed.
	return bInterfaceHidden && UI && UI->HasHud() && !UI->IsPartVisible(Tooltip);
}

void UBSPhotoSubsystem::ToggleInterface()
{
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	if (!UI || !UI->HasHud())
	{
		return;
	}
	const bool bHidden = IsInterfaceHidden();
	if (!bHidden && UI->GetModel().bTitle)
	{
		// The title is the game's door: it stays.
		return;
	}
	SetInterfaceHidden(!bHidden);
}

void UBSPhotoSubsystem::SetInterfaceHidden(bool bHidden)
{
	static const FName All(TEXT("all"));
	UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	if (!UI || !UI->HasHud() || bHidden == IsInterfaceHidden())
	{
		return;
	}
	if (bHidden)
	{
		FBSPhotoInterfaceCount Count;
		CountInterface(Count);
		DrawnBeforeHiding = Count.Drawn;
		if (!bHintGiven)
		{
			// Once in a session: the line waits in the chat for when the interface is back, and says how it came back.
			bHintGiven = true;
			UI->AddChatLine(UBSPhotoSettings::Get()->HiddenHint, FName(TEXT("chat.system")), false);
		}
	}
	UI->SetPartVisible(All, !bHidden);
	bInterfaceHidden = bHidden;
	// While it is hidden Escape is this subsystem's alone: it brings the interface back and does nothing else (no
	// menu opens under it). The component goes to the top of the controller's input for that.
	if (APlayerController* Controller = BoundController.Get(); Controller && InputComponent)
	{
		if (bHidden)
		{
			Controller->PopInputComponent(InputComponent);
			Controller->PushInputComponent(InputComponent);
		}
		for (FInputKeyBinding& Binding : InputComponent->KeyBindings)
		{
			if (Binding.Chord.Key == EKeys::Escape)
			{
				Binding.bConsumeInput = bHidden;
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Photo: the interface is %s"), bHidden ? TEXT("hidden") : TEXT("shown again"));
}

bool UBSPhotoSubsystem::CountInterface(FBSPhotoInterfaceCount& Out) const
{
	Out = FBSPhotoInterfaceCount();
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	const TSharedPtr<SBSHudRoot> Root = UI ? UI->GetRoot() : nullptr;
	if (!UI || !Root.IsValid())
	{
		return false;
	}
	Out.bHasHud = true;
	TArray<SBSHudRoot::FPartRect> Rects;
	Root->GetPartRects(Rects);
	TArray<FString> Names;
	for (const SBSHudRoot::FPartRect& Rect : Rects)
	{
		++Out.Parts;
		if (Rect.bVisible)
		{
			++Out.PartsDrawn;
			if (!IsPassingPart(Rect.Part))
			{
				Names.Add(Rect.Part.ToString());
			}
		}
	}
	for (const TCHAR* Layer : PhotoLayers)
	{
		if (UI->IsPartVisible(FName(Layer)))
		{
			++Out.LayersDrawn;
			Names.Add(FString(Layer));
		}
	}
	const TSharedPtr<SBSWorldLayer> World = Root->GetWorldLayer();
	if (World.IsValid() && UI->IsPartVisible(TEXT("world")) && World->GetVisibility().IsVisible())
	{
		const FBSUIModel& Model = UI->GetModel();
		Out.Plates = UI->IsPartVisible(TEXT("nameplates")) ? World->GetPlatesDrawn() : 0;
		Out.Bubbles = UI->IsPartVisible(TEXT("bubbles")) ? Model.Bubbles.Num() : 0;
		Out.Floating = UI->IsPartVisible(TEXT("floating")) ? Model.Floating.Num() : 0;
	}
	Names.Sort();
	Out.Drawn = FString::Join(Names, TEXT(" "));
	return true;
}

// ---------------------------------------------------------------------------------------------- the camera

ACameraActor* UBSPhotoSubsystem::EnsureCamera()
{
	if (ACameraActor* Existing = Camera.Get())
	{
		return Existing;
	}
	UWorld* World = GetWorld();
	APlayerController* Controller = GetController();
	if (!World || !Controller)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Photo: no player to give a camera to"));
		return nullptr;
	}
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float FieldOfView = 0.f;
	GetView(Location, Rotation, FieldOfView);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	ACameraActor* Made = World->SpawnActor<ACameraActor>(Location, Rotation, Params);
	if (!Made)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Photo: the camera could not be made"));
		return nullptr;
	}
	UCameraComponent* Lens = Made->GetCameraComponent();
	Lens->SetConstraintAspectRatio(false);
	Lens->SetFieldOfView(UBSPhotoSettings::Get()->DefaultFieldOfView);
	Lens->PostProcessBlendWeight = 1.f;
	ApplyExposure(Made);
	// The camera goes on while time stands still.
	Made->SetTickableWhenPaused(true);
	Camera = Made;
	CameraRoll = 0.f;
	bHasAimPoint = false;
	Controller->SetViewTarget(Made);
	return Made;
}

void UBSPhotoSubsystem::PlaceCamera(const FVector& Location, const FRotator& Rotation, float FieldOfView)
{
	ACameraActor* Made = EnsureCamera();
	if (!Made)
	{
		return;
	}
	Made->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	CameraRoll = Rotation.Roll;
	if (FieldOfView > 0.f)
	{
		Made->GetCameraComponent()->SetFieldOfView(FMath::Clamp(FieldOfView, 5.f, 150.f));
	}
}

bool UBSPhotoSubsystem::AimCamera(const FVector& Point, float ScreenX, float ScreenY)
{
	ACameraActor* Made = EnsureCamera();
	if (!Made)
	{
		return false;
	}
	const FVector Eye = Made->GetActorLocation();
	const FVector To = Point - Eye;
	if (To.SizeSquared() < 1.f)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Photo: the camera stands on the point it is to look at"));
		return false;
	}
	// The picture is 16 to 9 and the field of view runs across it.
	const float HalfAcross = FMath::Tan(FMath::DegreesToRadians(Made->GetCameraComponent()->FieldOfView * 0.5f));
	const float Aspect = 16.f / 9.f;
	const float WantRight = FMath::Atan((2.f * FMath::Clamp(ScreenX, 0.02f, 0.98f) - 1.f) * HalfAcross);
	const float WantUp = FMath::Atan((1.f - 2.f * FMath::Clamp(ScreenY, 0.02f, 0.98f)) * HalfAcross / Aspect);
	FRotator Rotation = To.Rotation();
	Rotation.Roll = 0.f;
	// Turn until the point is seen where it is wanted: yaw and pitch are not the picture's axes away from the horizon.
	for (int32 Step = 0; Step < 8; ++Step)
	{
		const FVector Local = Rotation.UnrotateVector(To);
		if (Local.X <= 1.e-3)
		{
			break;
		}
		const float Right = FMath::Atan2(static_cast<float>(Local.Y), static_cast<float>(Local.X));
		const float Up = FMath::Atan2(static_cast<float>(Local.Z), static_cast<float>(Local.X));
		Rotation.Yaw += FMath::RadiansToDegrees(Right - WantRight);
		Rotation.Pitch = FMath::Clamp(Rotation.Pitch + FMath::RadiansToDegrees(Up - WantUp), -89.f, 89.f);
	}
	Rotation.Roll = CameraRoll;
	Made->SetActorRotation(Rotation, ETeleportType::TeleportPhysics);
	AimPoint = Point;
	bHasAimPoint = true;
	return true;
}

void UBSPhotoSubsystem::SetCameraRoll(float Roll)
{
	if (ACameraActor* Made = EnsureCamera())
	{
		CameraRoll = Roll;
		FRotator Rotation = Made->GetActorRotation();
		Rotation.Roll = Roll;
		Made->SetActorRotation(Rotation, ETeleportType::TeleportPhysics);
	}
}

void UBSPhotoSubsystem::SetFieldOfView(float FieldOfView)
{
	if (ACameraActor* Made = EnsureCamera())
	{
		Made->GetCameraComponent()->SetFieldOfView(FMath::Clamp(FieldOfView, 5.f, 150.f));
	}
}

void UBSPhotoSubsystem::SetDepthOfField(float FocusCm, float Fstop, float SensorMm)
{
	ACameraActor* Made = EnsureCamera();
	if (!Made)
	{
		return;
	}
	const UBSPhotoSettings* Settings = UBSPhotoSettings::Get();
	FPostProcessSettings& Post = Made->GetCameraComponent()->PostProcessSettings;
	Post.bOverride_DepthOfFieldFocalDistance = true;
	Post.DepthOfFieldFocalDistance = FMath::Max(FocusCm, 1.f);
	Post.bOverride_DepthOfFieldFstop = true;
	Post.DepthOfFieldFstop = FMath::Clamp(Fstop > 0.f ? Fstop : Settings->DefaultFstop, 0.7f, 32.f);
	// The opening may be as wide as asked: the engine otherwise holds it at f/1.2.
	Post.bOverride_DepthOfFieldMinFstop = true;
	Post.DepthOfFieldMinFstop = 0.f;
	Post.bOverride_DepthOfFieldSensorWidth = true;
	Post.DepthOfFieldSensorWidth = FMath::Clamp(SensorMm > 0.f ? SensorMm : Settings->DefaultSensorWidth, 5.f, 200.f);
}

void UBSPhotoSubsystem::SwitchDepthOfFieldOff()
{
	if (ACameraActor* Made = EnsureCamera())
	{
		// A focus distance of nothing switches the engine's depth of field off; the override holds it off over the level's own.
		FPostProcessSettings& Post = Made->GetCameraComponent()->PostProcessSettings;
		Post.bOverride_DepthOfFieldFocalDistance = true;
		Post.DepthOfFieldFocalDistance = 0.f;
	}
}

ADirectionalLight* UBSPhotoSubsystem::FindSun() const
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		const UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Light && Light->IsUsedAsAtmosphereSunLight())
		{
			return *It;
		}
	}
	return nullptr;
}

bool UBSPhotoSubsystem::SetSun(float Elevation, float TravelYaw, const FLinearColor& Colour, float Intensity, float ExposureBias)
{
	// light-look-001: where the sky is placed (the zone) the light is fixed, one time of day: no sun is turned, not even
	// another light beside the sky. Only a level with a sun actor of its own and no sky (the test level) lets one turn.
	if (BSSun::Sky(GetWorld()))
	{
		return false;
	}
	ADirectionalLight* Found = Sun.IsValid() ? Sun.Get() : FindSun();
	ULightComponent* Light = Found ? Found->GetLightComponent() : nullptr;
	if (!Light)
	{
		return false;
	}
	if (!Sun.IsValid())
	{
		SunRotationBefore = Found->GetActorRotation();
		SunColourBefore = Light->GetLightColor();
		SunIntensityBefore = Light->Intensity;
		Sun = Found;
	}
	Found->SetActorRotation(FRotator(-Elevation, TravelYaw, 0.f));
	if (Colour.R + Colour.G + Colour.B > 0.f)
	{
		Light->SetLightColor(Colour);
	}
	if (Intensity > 0.f)
	{
		Light->SetIntensity(Intensity);
	}
	SunExposureBias = ExposureBias;
	ApplyExposure(Camera.Get());
	return true;
}

void UBSPhotoSubsystem::ApplyExposure(ACameraActor* Made) const
{
	if (Made)
	{
		FPostProcessSettings& Post = Made->GetCameraComponent()->PostProcessSettings;
		Post.bOverride_AutoExposureBias = SunExposureBias != 0.f;
		Post.AutoExposureBias = SunExposureBias;
	}
}

void UBSPhotoSubsystem::RestoreSun()
{
	if (ADirectionalLight* Found = Sun.Get())
	{
		Found->SetActorRotation(SunRotationBefore);
		if (ULightComponent* Light = Found->GetLightComponent())
		{
			Light->SetLightColor(SunColourBefore);
			Light->SetIntensity(SunIntensityBefore);
		}
	}
	Sun.Reset();
	SunExposureBias = 0.f;
	ApplyExposure(Camera.Get());
}

void UBSPhotoSubsystem::CameraOff()
{
	RestoreSun();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FreezeTimer);
	}
	if (IsFrozen())
	{
		SetFrozen(false);
	}
	APlayerController* Controller = GetController();
	if (ACameraActor* Made = Camera.Get())
	{
		if (Controller && Controller->GetPawn())
		{
			Controller->SetViewTarget(Controller->GetPawn());
		}
		Made->Destroy();
	}
	Camera.Reset();
	bHasAimPoint = false;
	CameraRoll = 0.f;
}

bool UBSPhotoSubsystem::GetView(FVector& OutLocation, FRotator& OutRotation, float& OutFieldOfView) const
{
	if (const ACameraActor* Made = Camera.Get())
	{
		OutLocation = Made->GetActorLocation();
		OutRotation = Made->GetActorRotation();
		OutFieldOfView = Made->GetCameraComponent()->FieldOfView;
		return true;
	}
	const APlayerController* Controller = GetController();
	if (Controller && Controller->PlayerCameraManager)
	{
		OutLocation = Controller->PlayerCameraManager->GetCameraLocation();
		OutRotation = Controller->PlayerCameraManager->GetCameraRotation();
		OutFieldOfView = Controller->PlayerCameraManager->GetFOVAngle();
		return true;
	}
	return false;
}

bool UBSPhotoSubsystem::GroundAt(float X, float Y, float& OutZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const float Reach = UBSPhotoSettings::Get()->GroundTraceReach;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSPhotoGround), false);
	if (const APlayerController* Controller = GetController())
	{
		Params.AddIgnoredActor(Controller->GetPawn());
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, FVector(X, Y, Reach), FVector(X, Y, -Reach), ECC_Visibility, Params))
	{
		OutZ = static_cast<float>(Hit.ImpactPoint.Z);
		return true;
	}
	return false;
}

bool UBSPhotoSubsystem::GroundUnder(const FVector& Point, float& OutZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSPhotoGroundUnder), false);
	if (const APlayerController* Controller = GetController())
	{
		Params.AddIgnoredActor(Controller->GetPawn());
	}
	// From three metres over the point: a bridge's deck or a roof high over it is not its ground.
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Point + FVector(0.f, 0.f, 300.f), Point - FVector(0.f, 0.f, UBSPhotoSettings::Get()->GroundTraceReach), ECC_Visibility, Params))
	{
		OutZ = static_cast<float>(Hit.ImpactPoint.Z);
		return true;
	}
	return false;
}

bool UBSPhotoSubsystem::GetHero(FVector& OutMiddle, float& OutFacingYaw) const
{
	const APlayerController* Controller = GetController();
	const ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Hero)
	{
		return false;
	}
	// The body's own bounds: in the saddle the body is not where the hero's capsule is.
	OutMiddle = Hero->GetMesh() ? Hero->GetMesh()->Bounds.Origin : Hero->GetActorLocation();
	OutFacingYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	return true;
}

FVector UBSPhotoSubsystem::GetAimPoint() const
{
	if (bHasAimPoint)
	{
		return AimPoint;
	}
	FVector Middle = FVector::ZeroVector;
	float Yaw = 0.f;
	GetHero(Middle, Yaw);
	return Middle;
}

// ---------------------------------------------------------------------------------------------- time

bool UBSPhotoSubsystem::IsFrozen() const
{
	const UWorld* World = GetWorld();
	return bFrozenByUs && World && World->IsPaused();
}

void UBSPhotoSubsystem::SetFrozen(bool bFrozen)
{
	UWorld* World = GetWorld();
	IBSPlayerKeys* Controller = Cast<IBSPlayerKeys>(GetController());
	if (!World || !Controller || bFrozen == IsFrozen())
	{
		return;
	}
	if (bFrozen)
	{
		// The game is paused; the player's controller keeps its whole tick, so the camera moves and a test script goes on.
		bFullTickBefore = Controller->GetFullTickWhenPaused();
		Controller->SetFullTickWhenPaused(true);
		UGameplayStatics::SetGamePaused(World, true);
		bFrozenByUs = World->IsPaused();
		// The renderer must not think the world paused: it would freeze its histories, and the anti-aliasing, the
		// clouds and every dithered edge would stay as the last moving frame left them (dotted patches in the sky of
		// the first stills, 21 Nov). The engine's own flag for a camera that moves in a paused world says so.
		bCameraMoveableBefore = World->bIsCameraMoveableWhenPaused;
		World->bIsCameraMoveableWhenPaused = true;
		if (!bFrozenByUs)
		{
			World->bIsCameraMoveableWhenPaused = bCameraMoveableBefore;
			Controller->SetFullTickWhenPaused(bFullTickBefore);
			UE_LOG(LogBrokenSky, Error, TEXT("Photo: the game would not stand still"));
		}
	}
	else
	{
		UGameplayStatics::SetGamePaused(World, false);
		World->bIsCameraMoveableWhenPaused = bCameraMoveableBefore;
		Controller->SetFullTickWhenPaused(bFullTickBefore);
		bFrozenByUs = false;
	}
}

void UBSPhotoSubsystem::FreezeIn(float Seconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (Seconds <= 0.f)
	{
		SetFrozen(true);
		return;
	}
	// The world's own timer: game time, so it is the clip's time whatever the game's speed is.
	World->GetTimerManager().SetTimer(FreezeTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetFrozen(true);
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoFreezeIn: time stands still now: %s"), IsFrozen() ? TEXT("yes") : TEXT("NO"));
	}), Seconds, false);
}

// ---------------------------------------------------------------------------------------------- the still

void UBSPhotoSubsystem::SetStillVariables(bool bForStill)
{
	TArray<TPair<FString, FString>> Wanted;
	StillVariables(Wanted);
	if (bForStill)
	{
		for (const TPair<FString, FString>& Pair : Wanted)
		{
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Pair.Key))
			{
				if (!VariablesBefore.Contains(Pair.Key))
				{
					VariablesBefore.Add(Pair.Key, Variable->GetString());
				}
				Variable->Set(*Pair.Value, ECVF_SetByConsole);
			}
		}
	}
	else
	{
		for (const TPair<FString, FString>& Pair : VariablesBefore)
		{
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Pair.Key))
			{
				Variable->Set(*Pair.Value, ECVF_SetByConsole);
			}
		}
		VariablesBefore.Reset();
	}
}

bool UBSPhotoSubsystem::TakeStill(const FString& Name, float SettleSeconds, int32 Width)
{
	UWorld* World = GetWorld();
	if (StillPhase != 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoShot %s: the still '%s' is still being made"), *Name, *StillName);
		return false;
	}
	if (!World || !GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoShot %s: the game has no picture"), *Name);
		return false;
	}
	const UBSPhotoSettings* Settings = UBSPhotoSettings::Get();
	StillName = FPaths::MakeValidFileName(Name.IsEmpty() ? FString(TEXT("still")) : Name);
	StillFile = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), Settings->StillFolder, StillName + TEXT(".png")));
	IFileManager::Get().Delete(*StillFile, false, true, true);
	// Another width keeps the settings' shape (1920 gives a quick look at a framing, at the window's cost).
	StillSize = FIntPoint(Settings->StillWidth, Settings->StillHeight);
	if (Width > 0)
	{
		StillSize.X = FMath::Clamp(Width, 320, 8192);
		StillSize.Y = FMath::Max(FMath::RoundToInt32(static_cast<float>(StillSize.X) * Settings->StillHeight / FMath::Max(Settings->StillWidth, 1)), 180);
	}
	StillAsked = FPlatformTime::Seconds();
	StillDue = StillAsked + (SettleSeconds >= 0.f ? SettleSeconds : Settings->SettleSeconds);

	// The textures for a picture twice the window's size begin to come in now.
	SetStillVariables(true);

	// The grass round the camera, at once: with time standing still the landscape would not make it.
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float FieldOfView = 0.f;
	if (GetView(Location, Rotation, FieldOfView))
	{
		if (ULandscapeSubsystem* Land = World->GetSubsystem<ULandscapeSubsystem>())
		{
			TArray<FVector> Cameras = { Location };
			Land->RegenerateGrass(false, true, MakeArrayView(Cameras));
		}
	}

	// The hero, what he carries and what he rides at their finest textures, whatever the window would ask for.
	if (const APlayerController* Controller = GetController())
	{
		if (AActor* Hero = Controller->GetPawn())
		{
			TArray<AActor*> Bodies;
			Hero->GetAttachedActors(Bodies, true, true);
			Bodies.Add(Hero);
			for (AActor* Body : Bodies)
			{
				TInlineComponentArray<UMeshComponent*> Meshes(Body);
				for (UMeshComponent* Mesh : Meshes)
				{
					Mesh->PrestreamTextures(Settings->SettleSeconds + 20.f, true);
				}
			}
		}
	}

	StillPhase = 1;
	StillTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSPhotoSubsystem::TickStill), 0.f);
	return true;
}

bool UBSPhotoSubsystem::TickStill(float DeltaSeconds)
{
	const double Now = FPlatformTime::Seconds();
	if (StillPhase == 1 && Now >= StillDue)
	{
		BeginCapture();
	}
	else if (StillPhase == 2 && Now - StillCaptureAsked > 60.0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoShot %s: NO picture came from the engine in 60 s"), *StillName);
		StillPhase = 3;
	}
	if (StillPhase == 3)
	{
		// The handle is this very ticker's: it ends by returning false.
		StillTicker.Reset();
		EndStill();
		return false;
	}
	return true;
}

void UBSPhotoSubsystem::BeginCapture()
{
	const UBSPhotoSettings* Settings = UBSPhotoSettings::Get();
	FViewport* Viewport = (GEngine && GEngine->GameViewport) ? GEngine->GameViewport->Viewport : nullptr;
	if (!Viewport)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoShot %s: the game has no picture"), *StillName);
		StillPhase = 3;
		return;
	}
	// Whatever texture is still on its way arrives first (it waits no longer than the settings say).
	if (Settings->StreamingWaitSeconds > 0.f)
	{
		IStreamingManager::Get().StreamAllResources(Settings->StreamingWaitSeconds);
	}
	// The engine hands the pixels to whoever listens instead of writing a file: this still writes its own, and says so.
	CaptureHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UBSPhotoSubsystem::OnCaptured);
	FHighResScreenshotConfig& Config = GetHighResScreenshotConfig();
	Config.SetHDRCapture(false);
	Config.bDumpBufferVisualizationTargets = false;
	StillCaptureAsked = FPlatformTime::Seconds();
	StillPhase = 2;
	if (!Config.SetResolution(static_cast<uint32>(StillSize.X), static_cast<uint32>(StillSize.Y), 1.f) || !Viewport->TakeHighResScreenShot())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoShot %s: NO: the engine refused a picture of %d x %d"), *StillName, StillSize.X, StillSize.Y);
		StillPhase = 3;
	}
}

void UBSPhotoSubsystem::OnCaptured(int32 Width, int32 Height, const TArray<FColor>& Bitmap)
{
	if (StillPhase != 2)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const bool bSize = Bitmap.Num() == Width * Height && Width > 0 && Height > 0;
	bool bSaved = false;
	if (bSize)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(StillFile), true);
		bSaved = FImageUtils::SaveImageByExtension(*StillFile, FImageView(Bitmap.GetData(), Width, Height, EGammaSpace::sRGB));
	}
	const int64 Bytes = bSaved ? IFileManager::Get().FileSize(*StillFile) : -1;
	if (bSaved && Bytes > 0)
	{
		++StillsWritten;
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float FieldOfView = 0.f;
		GetView(Location, Rotation, FieldOfView);
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoShot %s: written %s, %d x %d, %lld KB, %.1f s after the command (%.1f s in the engine, %d frames run up); from x=%.0f y=%.0f z=%.0f yaw=%.1f pitch=%.1f fov=%.1f, time %s"),
			*StillName, *StillFile, Width, Height, Bytes / 1024, Now - StillAsked, Now - StillCaptureAsked, UBSPhotoSettings::Get()->RunUpFrames,
			Location.X, Location.Y, Location.Z, Rotation.Yaw, Rotation.Pitch, FieldOfView, IsFrozen() ? TEXT("stands still") : TEXT("runs"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoShot %s: NO file written (%d x %d, %d pixels came)"), *StillName, Width, Height, Bitmap.Num());
	}
	StillPhase = 3;
}

void UBSPhotoSubsystem::EndStill()
{
	if (CaptureHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
		CaptureHandle.Reset();
	}
	if (StillTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(StillTicker);
		StillTicker.Reset();
	}
	SetStillVariables(false);
	// The engine keeps the last high-resolution size for the next one: a plain picture is the window's size again.
	GScreenshotResolutionX = 0;
	GScreenshotResolutionY = 0;
	GIsHighResScreenshot = false;
	StillPhase = 0;
}

// ---------------------------------------------------------------------------------------------- the report

bool UBSPhotoSubsystem::IsAllOff() const
{
	const UWorld* World = GetWorld();
	return !Camera.IsValid() && !Sun.IsValid() && SunExposureBias == 0.f && !bFrozenByUs && !(World && World->IsPaused())
		&& StillPhase == 0 && !StillTicker.IsValid() && !CaptureHandle.IsValid() && VariablesBefore.Num() == 0;
}

void UBSPhotoSubsystem::LogState() const
{
	const UWorld* World = GetWorld();
	FBSPhotoInterfaceCount Count;
	if (CountInterface(Count))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: interface %s: %d of %d groups drawn, %d layers, %d name plates, %d bubbles, %d numbers; drawn: %s"),
			IsInterfaceHidden() ? TEXT("hidden") : TEXT("shown"), Count.PartsDrawn, Count.Parts, Count.LayersDrawn, Count.Plates, Count.Bubbles, Count.Floating,
			Count.Drawn.IsEmpty() ? TEXT("nothing") : *Count.Drawn);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: interface: no HUD on this level"));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: Alt+Z %s"), InputComponent ? TEXT("bound") : TEXT("NOT bound"));
	if (const ACameraActor* Made = Camera.Get())
	{
		const FVector At = Made->GetActorLocation();
		const FRotator Turn = Made->GetActorRotation();
		const UCameraComponent* Lens = Made->GetCameraComponent();
		const FPostProcessSettings& Post = Lens->PostProcessSettings;
		FString Depth = TEXT("the level's own");
		if (Post.bOverride_DepthOfFieldFocalDistance)
		{
			Depth = Post.DepthOfFieldFocalDistance > 0.f
				? FString::Printf(TEXT("sharp at %.0f cm, f/%.1f, sensor %.0f mm"), Post.DepthOfFieldFocalDistance, Post.DepthOfFieldFstop, Post.DepthOfFieldSensorWidth)
				: FString(TEXT("off"));
		}
		FVector Middle = FVector::ZeroVector;
		float Yaw = 0.f;
		const bool bHero = GetHero(Middle, Yaw);
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: camera on at x=%.0f y=%.0f z=%.0f yaw=%.1f pitch=%.1f roll=%.1f fov=%.1f; depth of field %s; the hero %.0f cm away"),
			At.X, At.Y, At.Z, Turn.Yaw, Turn.Pitch, Turn.Roll, Lens->FieldOfView, *Depth, bHero ? FVector::Dist(At, Middle) : -1.0);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: camera off"));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: time %s; stills written %d%s"), (World && World->IsPaused()) ? TEXT("stands still") : TEXT("runs"), StillsWritten,
		StillPhase != 0 ? *FString::Printf(TEXT("; '%s' is being made"), *StillName) : TEXT(""));
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoState: nothing left behind (no camera, time runs, no ticker, the console variables as they were): %s"), IsAllOff() ? TEXT("yes") : TEXT("NO"));
}
