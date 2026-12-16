#include "BSPhotoCheats.h"
#include "BSPhotoSettings.h"
#include "BSPhotoSubsystem.h"
#include "BSActionAnimator.h"
#include "BSHeroCharacter.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Components/LightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/Parse.h"

void UBSPhotoCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSPhotoCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSPhotoCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	// The player's controller may have made its cheat manager already.
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

bool UBSPhotoCheats::ProcessConsoleExec(const TCHAR* Cmd, FOutputDevice& Ar, UObject* Executor)
{
	const TCHAR* Args = Cmd;
	if (!FParse::Command(&Args, TEXT("BSPhotoSun")))
	{
		return Super::ProcessConsoleExec(Cmd, Ar, Executor);
	}

	// Packaged builds strip Exec's default arguments. Supply any missing tail before the usual parser runs.
	static const TCHAR* const Defaults[] = { TEXT(" -999"), TEXT(" -22.5"), TEXT(" 0"), TEXT(" 0"), TEXT(" 0"), TEXT(" 0"), TEXT(" 0") };
	FString Command(Cmd);
	FString Arg;
	for (const TCHAR* Default : Defaults)
	{
		if (!FParse::Token(Args, Arg, false))
		{
			Command += Default;
		}
	}
	return Super::ProcessConsoleExec(*Command, Ar, Executor);
}

UBSPhotoSubsystem* UBSPhotoCheats::GetPhoto() const
{
	UBSPhotoSubsystem* Photo = UBSPhotoSubsystem::Get(this);
	if (!Photo)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhoto: no photo subsystem in this world"));
	}
	return Photo;
}

FVector UBSPhotoCheats::OverGround(const UBSPhotoSubsystem* Photo, const FVector& Eye) const
{
	float Ground = 0.f;
	const float Least = UBSPhotoSettings::Get()->LeastCameraHeight;
	if (Photo && Photo->GroundUnder(Eye, Ground) && Eye.Z < Ground + Least)
	{
		return FVector(Eye.X, Eye.Y, Ground + Least);
	}
	return Eye;
}

// ---------------------------------------------------------------------------------------------- the camera's place

void UBSPhotoCheats::BSPhotoCam(float X, float Y, float Z, float Yaw, float Pitch, float Roll, float Fov)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->PlaceCamera(FVector(X, Y, Z), FRotator(Pitch, Yaw, Roll), Fov);
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoCamOver(float X, float Y, float Up, float Yaw, float Pitch, float Roll, float Fov)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	if (!Photo)
	{
		return;
	}
	float Ground = 0.f;
	if (!Photo->GroundAt(X, Y, Ground))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoCamOver: nothing solid at x=%.0f y=%.0f"), X, Y);
		return;
	}
	Photo->PlaceCamera(FVector(X, Y, Ground + Up), FRotator(Pitch, Yaw, Roll), Fov);
	BSPhotoWhere();
}

void UBSPhotoCheats::BSPhotoCamHero(float Distance, float Around, float Up, float Fov)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	FVector Middle = FVector::ZeroVector;
	float Facing = 0.f;
	if (!Photo)
	{
		return;
	}
	if (!Photo->GetHero(Middle, Facing))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoCamHero: the player has no hero"));
		return;
	}
	// His left is at his facing less ninety degrees: 90 puts the camera there.
	const FVector Out = FRotator(0.f, Facing - Around, 0.f).Vector();
	const FVector Eye = OverGround(Photo, Middle + Out * FMath::Max(Distance, 30.f) + FVector(0.f, 0.f, Up));
	Photo->PlaceCamera(Eye, (Middle - Eye).Rotation(), Fov);
	Photo->AimCamera(Middle, 0.5f, 0.5f);
	BSPhotoWhere();
}

void UBSPhotoCheats::BSPhotoCamLooking(float Yaw, float Pitch, float Distance, float Fov, float Ahead)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	FVector Middle = FVector::ZeroVector;
	float Facing = 0.f;
	if (!Photo)
	{
		return;
	}
	if (!Photo->GetHero(Middle, Facing))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoCamLooking: the player has no hero"));
		return;
	}
	const FVector At = Middle + FRotator(0.f, Facing, 0.f).Vector() * Ahead;
	const FRotator Way(FMath::Clamp(Pitch, -89.f, 89.f), Yaw, 0.f);
	const FVector Eye = OverGround(Photo, At - Way.Vector() * FMath::Max(Distance, 30.f));
	Photo->PlaceCamera(Eye, Way, Fov);
	Photo->AimCamera(At, 0.5f, 0.5f);
	BSPhotoWhere();
}

void UBSPhotoCheats::BSPhotoCamHere()
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float Fov = 0.f;
	if (Photo && Photo->GetView(Location, Rotation, Fov))
	{
		Photo->PlaceCamera(Location, Rotation, Fov);
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoMove(float Forward, float Right, float Up)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float Fov = 0.f;
	if (Photo && Photo->GetView(Location, Rotation, Fov))
	{
		const FRotationMatrix Axes(Rotation);
		Location += Axes.GetUnitAxis(EAxis::X) * Forward + Axes.GetUnitAxis(EAxis::Y) * Right + Axes.GetUnitAxis(EAxis::Z) * Up;
		Photo->PlaceCamera(Location, Rotation, 0.f);
		BSPhotoWhere();
	}
}

// ---------------------------------------------------------------------------------------------- where it looks

void UBSPhotoCheats::BSPhotoLookAt(float X, float Y, float Z, float ScreenX, float ScreenY)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	if (Photo && Photo->AimCamera(FVector(X, Y, Z), ScreenX, ScreenY))
	{
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoLookAtOver(float X, float Y, float Up, float ScreenX, float ScreenY)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	if (!Photo)
	{
		return;
	}
	float Ground = 0.f;
	if (!Photo->GroundAt(X, Y, Ground))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoLookAtOver: nothing solid at x=%.0f y=%.0f"), X, Y);
		return;
	}
	if (Photo->AimCamera(FVector(X, Y, Ground + Up), ScreenX, ScreenY))
	{
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoLookAtHero(float Up, float ScreenX, float ScreenY)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	FVector Middle = FVector::ZeroVector;
	float Facing = 0.f;
	if (!Photo)
	{
		return;
	}
	if (!Photo->GetHero(Middle, Facing))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoLookAtHero: the player has no hero"));
		return;
	}
	if (Photo->AimCamera(Middle + FVector(0.f, 0.f, Up), ScreenX, ScreenY))
	{
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoFov(float Fov)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->SetFieldOfView(Fov);
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoRoll(float Roll)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->SetCameraRoll(Roll);
		BSPhotoWhere();
	}
}

void UBSPhotoCheats::BSPhotoDof(float FocusCm, float Fstop, float SensorMm)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	if (!Photo)
	{
		return;
	}
	if (FocusCm == 0.f)
	{
		Photo->SwitchDepthOfFieldOff();
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoDof: the depth of field is off"));
		return;
	}
	float Focus = FocusCm;
	if (Focus < 0.f)
	{
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float Fov = 0.f;
		Photo->GetView(Location, Rotation, Fov);
		// Along the lens's own axis: that is what the engine's focus distance is.
		Focus = static_cast<float>(FVector::DotProduct(Photo->GetAimPoint() - Location, Rotation.Vector()));
		if (Focus < 1.f)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoDof: what the camera was turned to is behind it"));
			return;
		}
	}
	Photo->SetDepthOfField(Focus, Fstop, SensorMm);
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoDof: sharp at %.0f cm, f/%.1f, sensor %.0f mm"), Focus, Fstop, SensorMm);
}

void UBSPhotoCheats::BSPhotoSun(float Elevation, float TravelYaw, float R, float G, float B, float Intensity, float ExposureBias)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	if (!Photo)
	{
		return;
	}
	if (Elevation <= -900.f)
	{
		Photo->RestoreSun();
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoSun: the level's own sun again"));
		return;
	}
	Elevation = FMath::Clamp(Elevation, -20.f, 89.f);
	const auto Channel = [](float Value) { return static_cast<uint8>(FMath::Clamp(Value, 0.f, 255.f)); };
	// Not named RGB: that is a macro of the Windows headers, and the unity build sees them (22 Nov: C2065).
	const FColor Bytes(Channel(R), Channel(G), Channel(B));
	const FLinearColor Colour = R + G + B > 0.f ? FLinearColor(Bytes) : FLinearColor::Black;
	if (!Photo->SetSun(Elevation, TravelYaw, Colour, Intensity, ExposureBias))
	{
		// light-look-001: the zone's sky keeps its sun on its own actor and its light is fixed (one time of day); only a
		// level with a sun actor of its own (the test level) lets its sun be turned.
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoSun: the light is fixed in this level: no sun is turned"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoSun: %.1f degrees up, its light towards yaw %.1f, colour %.0f %.0f %.0f, %.1f lux, exposure %+.1f"),
		Elevation, TravelYaw, static_cast<float>(Bytes.R), static_cast<float>(Bytes.G), static_cast<float>(Bytes.B), Intensity, ExposureBias);
}

// ---------------------------------------------------------------------------------------------- time and the pose

void UBSPhotoCheats::BSPhotoFreeze(int32 On)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->SetFrozen(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoFreeze: time %s"), Photo->IsFrozen() ? TEXT("stands still") : TEXT("runs"));
	}
}

void UBSPhotoCheats::BSPhotoFreezeIn(float Seconds)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->FreezeIn(Seconds);
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoFreezeIn: time stands still in %.2f s of game time"), Seconds);
	}
}

void UBSPhotoCheats::BSPhotoPose(FName Clip, float Seconds)
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	const APlayerController* Controller = GetPlayerController();
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	IBSActionAnimator* Anim = (Hero && Hero->GetMesh()) ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
	if (!Photo || !Anim)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoPose: the player has no hero with clips"));
		return;
	}
	if (Clip.IsNone() || !Anim->HasNamedClip(Clip))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoPose: the hero has no clip '%s'"), *Clip.ToString());
		return;
	}
	const float Length = Anim->PlayAction(Clip);
	if (Seconds > 0.f)
	{
		Photo->FreezeIn(Seconds);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoPose: %s plays (%.2f s)%s"), *Clip.ToString(), Length,
		Seconds > 0.f ? *FString::Printf(TEXT("; time stands still %.2f s into it"), Seconds) : TEXT(""));
}

void UBSPhotoCheats::BSPhotoHeroLook(float X, float Y, float Z)
{
	const APlayerController* Controller = GetPlayerController();
	IBSHeroPawn* Hero = Controller ? Cast<IBSHeroPawn>(Controller->GetPawn()) : nullptr;
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoHeroLook: the player has no hero"));
		return;
	}
	if (X == 0.f && Y == 0.f && Z == 0.f)
	{
		Hero->ClearLookAt();
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoHeroLook: the hero's head is his own again"));
		return;
	}
	Hero->SetLookAt(FVector(X, Y, Z));
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoHeroLook: the hero looks at x=%.0f y=%.0f z=%.0f"), X, Y, Z);
}

// ---------------------------------------------------------------------------------------------- the picture

void UBSPhotoCheats::BSPhotoShot(const FString& Name, float SettleSeconds, int32 Width)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		if (Photo->TakeStill(Name, SettleSeconds, Width))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoShot %s: asked for; the textures and the grass come in first"), *Name);
		}
	}
}

void UBSPhotoCheats::BSPhotoOff()
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->CameraOff();
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoOff: the hero's own camera again; time %s"), Photo->IsFrozen() ? TEXT("stands still") : TEXT("runs"));
	}
}

void UBSPhotoCheats::BSPhotoWhere()
{
	UBSPhotoSubsystem* Photo = GetPhoto();
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float Fov = 0.f;
	if (Photo && Photo->GetView(Location, Rotation, Fov))
	{
		FVector Middle = FVector::ZeroVector;
		float Facing = 0.f;
		const bool bHero = Photo->GetHero(Middle, Facing);
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoWhere: BSPhotoCam %.0f %.0f %.0f %.1f %.1f %.1f %.1f   (%s; the hero %.0f cm away)"),
			Location.X, Location.Y, Location.Z, Rotation.Yaw, Rotation.Pitch, Rotation.Roll, Fov,
			Photo->IsCameraOn() ? TEXT("the photo camera") : TEXT("the player's own camera"), bHero ? FVector::Dist(Location, Middle) : -1.0);
	}
}

// ---------------------------------------------------------------------------------------------- the interface

void UBSPhotoCheats::BSPhotoHide(int32 On)
{
	if (UBSPhotoSubsystem* Photo = GetPhoto())
	{
		if (On < 0)
		{
			Photo->ToggleInterface();
		}
		else
		{
			Photo->SetInterfaceHidden(On != 0);
		}
	}
}

void UBSPhotoCheats::BSPhotoKey()
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	// Alt goes down, then the key goes down and up, then Alt comes up, a frame apart each: the game reads which
	// modifier keys are held from the keys themselves, once a frame.
	const FKey Key = UBSPhotoSettings::Get()->HideInterfaceKey;
	TSharedRef<int32> Step = MakeShared<int32>(0);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Key, Step](float)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		auto Event = [](const FKey& Pressed, bool bAlt)
		{
			const uint32* KeyCode = nullptr;
			const uint32* CharCode = nullptr;
			FInputKeyManager::Get().GetCodesFromKey(Pressed, KeyCode, CharCode);
			const FModifierKeysState Modifiers(false, false, false, false, bAlt, false, false, false, false);
			return FKeyEvent(Pressed, Modifiers, 0, false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
		};
		const int32 Now = (*Step)++;
		switch (Now)
		{
		case 0: Slate.ProcessKeyDownEvent(Event(EKeys::LeftAlt, true)); return true;
		case 2: Slate.ProcessKeyDownEvent(Event(Key, true)); return true;
		case 4: Slate.ProcessKeyUpEvent(Event(Key, true)); return true;
		case 6: Slate.ProcessKeyUpEvent(Event(EKeys::LeftAlt, false)); return false;
		default: return true;
		}
	}), 0.f);
	UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoKey: Alt+%s pressed and let go"), *Key.ToString());
}

void UBSPhotoCheats::BSPhotoState()
{
	if (const UBSPhotoSubsystem* Photo = GetPhoto())
	{
		Photo->LogState();
	}
}

void UBSPhotoCheats::BSPhotoExpect(const FString& What, const FString& Value)
{
	const UBSPhotoSubsystem* Photo = GetPhoto();
	if (!Photo)
	{
		return;
	}
	bool bYes = false;
	FString Detail;
	if (What.Equals(TEXT("interface"), ESearchCase::IgnoreCase))
	{
		FBSPhotoInterfaceCount Count;
		if (!Photo->CountInterface(Count))
		{
			Detail = TEXT("no HUD on this level");
		}
		else if (Value.Equals(TEXT("hidden"), ESearchCase::IgnoreCase))
		{
			bYes = Photo->IsInterfaceHidden() && Count.Total() == 0;
			Detail = FString::Printf(TEXT("%d of %d groups drawn, %d layers, %d name plates, %d bubbles, %d numbers%s%s"),
				Count.PartsDrawn, Count.Parts, Count.LayersDrawn, Count.Plates, Count.Bubbles, Count.Floating, Count.Drawn.IsEmpty() ? TEXT("") : TEXT("; drawn: "), *Count.Drawn);
		}
		else if (Value.Equals(TEXT("shown"), ESearchCase::IgnoreCase))
		{
			bYes = !Photo->IsInterfaceHidden() && Count.PartsDrawn > 0 && Count.LayersDrawn > 0;
			Detail = FString::Printf(TEXT("%d of %d groups drawn, %d layers, %d name plates, %d bubbles, %d numbers; drawn: %s"),
				Count.PartsDrawn, Count.Parts, Count.LayersDrawn, Count.Plates, Count.Bubbles, Count.Floating, *Count.Drawn);
		}
		else if (Value.Equals(TEXT("back"), ESearchCase::IgnoreCase))
		{
			const FString& Before = Photo->GetDrawnBeforeHiding();
			bYes = !Photo->IsInterfaceHidden() && !Before.IsEmpty() && Count.Drawn == Before;
			Detail = bYes
				? FString::Printf(TEXT("the same %d groups and %d layers as before it was hidden: %s; %d name plates, %d bubbles, %d numbers"), Count.PartsDrawn, Count.LayersDrawn, *Count.Drawn, Count.Plates, Count.Bubbles, Count.Floating)
				: FString::Printf(TEXT("before it was hidden: [%s]; now: [%s]"), *Before, *Count.Drawn);
		}
		else
		{
			Detail = TEXT("want hidden, shown or back");
		}
	}
	else if (What.Equals(TEXT("hint"), ESearchCase::IgnoreCase))
	{
		int32 Found = 0;
		if (UBSUISubsystem* UI = UBSUISubsystem::Get(this))
		{
			const FString& Hint = UBSPhotoSettings::Get()->HiddenHint;
			for (const FBSUIChatLine& Line : UI->GetChat().Lines)
			{
				if (Line.Body.Contains(Hint) || (Line.Prefix + Line.Name + Line.Body).Contains(Hint))
				{
					++Found;
				}
			}
		}
		bYes = Found == FCString::Atoi(*Value);
		Detail = FString::Printf(TEXT("the chat holds the line %d times"), Found);
	}
	else if (What.Equals(TEXT("camera"), ESearchCase::IgnoreCase))
	{
		bYes = Photo->IsCameraOn() == Value.Equals(TEXT("on"), ESearchCase::IgnoreCase);
		Detail = Photo->IsCameraOn() ? TEXT("the photo camera is on") : TEXT("the hero's own camera");
	}
	else if (What.Equals(TEXT("time"), ESearchCase::IgnoreCase))
	{
		const UWorld* World = GetWorld();
		const bool bStill = World && World->IsPaused();
		bYes = bStill == Value.Equals(TEXT("still"), ESearchCase::IgnoreCase);
		Detail = bStill ? TEXT("time stands still") : TEXT("time runs");
	}
	else if (What.Equals(TEXT("stills"), ESearchCase::IgnoreCase))
	{
		bYes = Photo->GetStillsWritten() >= FCString::Atoi(*Value) && !Photo->IsStillPending();
		Detail = FString::Printf(TEXT("%d written%s"), Photo->GetStillsWritten(), Photo->IsStillPending() ? TEXT(", one still being made") : TEXT(""));
	}
	else if (What.Equals(TEXT("sun"), ESearchCase::IgnoreCase))
	{
		ADirectionalLight* Found = Photo->FindSun();
		const ULightComponent* Light = Found ? Found->GetLightComponent() : nullptr;
		if (Light)
		{
			const FRotator Rotation = Found->GetActorRotation();
			const FColor Colour = Light->GetLightColor().ToFColorSRGB();
			Detail = FString::Printf(TEXT("%.1f degrees up, travel yaw %.1f, roll %.1f, sRGB %d %d %d, %.1f lux"),
				-Rotation.Pitch, Rotation.Yaw, Rotation.Roll, Colour.R, Colour.G, Colour.B, Light->Intensity);
			if (Value.Equals(TEXT("before"), ESearchCase::IgnoreCase))
			{
				MeasuredSun = Found;
				MeasuredSunRotation = Rotation;
				MeasuredSunColour = Colour;
				MeasuredSunIntensity = Light->Intensity;
				bYes = true;
			}
			else if (Value.Equals(TEXT("back"), ESearchCase::IgnoreCase))
			{
				bYes = MeasuredSun.Get() == Found && Rotation.Equals(MeasuredSunRotation, 0.1) && Colour == MeasuredSunColour
					&& FMath::IsNearlyEqual(Light->Intensity, MeasuredSunIntensity, 0.1f);
			}
			else
			{
				bYes = Value.IsNumeric() && FMath::IsNearlyEqual(-Rotation.Pitch, FCString::Atod(*Value), 0.1);
			}
		}
		else
		{
			Detail = TEXT("the level has no sun");
		}
	}
	else if (What.Equals(TEXT("clean"), ESearchCase::IgnoreCase))
	{
		bYes = Photo->IsAllOff();
		Detail = TEXT("no camera, time runs, no ticker, the console variables as they were");
	}
	else
	{
		Detail = TEXT("want interface, hint, camera, time, stills, sun or clean");
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSPhotoExpect %s %s: yes (%s)"), *What, *Value, *Detail);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSPhotoExpect %s %s: NO (%s)"), *What, *Value, *Detail);
	}
}
