#include "BSLoadingCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSLoadingSettings.h"
#include "BSLoadingSubsystem.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "UObject/UObjectIterator.h"

void UBSLoadingCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSLoadingCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSLoadingCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

UBSLoadingSubsystem* UBSLoadingCheats::GetLoading() const
{
	UBSLoadingSubsystem* Loading = UBSLoadingSubsystem::Get(this);
	if (!Loading)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoading: this game has no loading subsystem"));
	}
	return Loading;
}

void UBSLoadingCheats::BSLoadingState()
{
	if (UBSLoadingSubsystem* Loading = GetLoading())
	{
		Loading->Prepare();
		Loading->LogState();
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingState: now: %s"), *Loading->MeasureNow().Describe());
	}
}

void UBSLoadingCheats::BSLoadingLines()
{
	if (UBSLoadingSubsystem* Loading = GetLoading())
	{
		Loading->Prepare();
		Loading->LogLines();
	}
}

void UBSLoadingCheats::BSLoadingShow(int32 Still, int32 Line, float Seconds)
{
	if (UBSLoadingSubsystem* Loading = GetLoading())
	{
		Loading->Prepare();
		Loading->ShowOnly(Still - 1, Line - 1, Seconds);
	}
}

void UBSLoadingCheats::BSLoadingPlace(const FString& Name, const FString& Region)
{
	if (UBSLoadingSubsystem* Loading = GetLoading())
	{
		Loading->Prepare();
		Loading->ShowPlace(Name == TEXT("none") ? FString() : Name.Replace(TEXT("_"), TEXT(" ")), Region.Replace(TEXT("_"), TEXT(" ")));
	}
}

void UBSLoadingCheats::BSLoadingCover()
{
	if (UBSLoadingSubsystem* Loading = GetLoading())
	{
		Loading->Cover(TEXT("a test asks for the screen"), UBSLoadingSettings::Get()->MaxWaitMoveSeconds, nullptr, true);
	}
}

void UBSLoadingCheats::BSLoadingMove(float X, float Y, float Z, float Yaw)
{
	UBSLoadingSubsystem* Loading = GetLoading();
	APlayerController* Controller = GetPlayerController();
	if (!Loading || !Controller || !Controller->GetPawn())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoadingMove: the player has no hero"));
		return;
	}
	const TWeakObjectPtr<APlayerController> Weak(Controller);
	const FVector Where(X, Y, Z);
	Loading->Cover(FString::Printf(TEXT("the hero is moved far at once, to (%.0f, %.0f, %.0f)"), X, Y, Z), UBSLoadingSettings::Get()->MaxWaitMoveSeconds, [Weak, Where, Yaw]()
	{
		APlayerController* Now = Weak.Get();
		ACharacter* Hero = Now ? Cast<ACharacter>(Now->GetPawn()) : nullptr;
		if (Hero)
		{
			const FVector From = Hero->GetActorLocation();
			Hero->SetActorLocationAndRotation(Where, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Hero->GetCharacterMovement()->StopMovementImmediately();
			Now->SetControlRotation(FRotator(Now->GetControlRotation().Pitch, Yaw, 0.f));
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingMove: behind the screen the hero is moved %.0f m, from (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f)"), FVector::Dist(From, Where) / 100.0,
				From.X, From.Y, From.Z, Where.X, Where.Y, Where.Z);
		}
	}, true);
}

void UBSLoadingCheats::BSLoadingFarMoves(int32 On)
{
	if (UBSLoadingSubsystem* Loading = GetLoading())
	{
		Loading->SetFarMoves(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingFarMoves: a far move nobody announced is %s"), On != 0 ? TEXT("covered") : TEXT("not covered"));
	}
}

void UBSLoadingCheats::BSLoadingFell()
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Player)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoadingFell: the player has no unit of combat"));
		return;
	}
	Player->ApplyDamage(Player->GetMaxHealth() * 10.f, nullptr, NAME_None);
	FString Place;
	const FVector Where = Combat->FindRevivePoint(Player->GetUnitLocation(), Place);
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingFell: the hero %s; he will stand again at %s, %.0f m away, in %.1f s"), Player->IsDead() ? TEXT("has fallen") : TEXT("did NOT fall"), *Place,
		FVector::Dist2D(Where, Player->GetUnitLocation()) / 100.0, Combat->GetPlayerReviveLeft());
}

void UBSLoadingCheats::BSLoadingView(float X, float Y, float Z, float ToX, float ToY, float ToZ, float FieldOfView)
{
	APlayerController* Controller = GetPlayerController();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return;
	}
	const FVector Eye(X, Y, Z);
	const FVector At(ToX, ToY, ToZ);
	ACameraActor* Camera = ViewCamera.Get();
	if (!Camera)
	{
		Camera = World->SpawnActor<ACameraActor>(Eye, FRotator::ZeroRotator);
		ViewCamera = Camera;
	}
	if (Camera)
	{
		Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
		Camera->GetCameraComponent()->SetFieldOfView(FieldOfView);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Controller->SetViewTarget(Camera);
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingView: from (%.0f, %.0f, %.0f) towards (%.0f, %.0f, %.0f), %.0f degrees wide"), X, Y, Z, ToX, ToY, ToZ, FieldOfView);
	}
}

void UBSLoadingCheats::BSLoadingViewOff()
{
	APlayerController* Controller = GetPlayerController();
	if (Controller && Controller->GetPawn())
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
	if (ACameraActor* Camera = ViewCamera.Get())
	{
		Camera->Destroy();
	}
}

void UBSLoadingCheats::BSLoadingPress(const FString& Key, int32 Down)
{
	const FKey Which(*Key);
	if (!Which.IsValid() || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoadingPress: '%s' is no key the engine knows"), *Key);
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const bool bDown = Down != 0;
	bool bTaken = false;
	if (Which.IsMouseButton())
	{
		// At the middle of the game's own window, wherever the real pointer is.
		FVector2D At = Slate.GetCursorPos();
		const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		if (Window.IsValid())
		{
			At = Window->GetPositionInScreen() + Window->GetSizeInScreen() * 0.5;
		}
		TSet<FKey> Pressed;
		if (bDown)
		{
			Pressed.Add(Which);
		}
		const FPointerEvent Event(0, At, At, Pressed, Which, 0.f, FModifierKeysState());
		bTaken = bDown ? Slate.ProcessMouseButtonDownEvent(nullptr, Event) : Slate.ProcessMouseButtonUpEvent(Event);
	}
	else
	{
		const FKeyEvent Event(Which, FModifierKeysState(), 0, false, 0, 0);
		bTaken = bDown ? Slate.ProcessKeyDownEvent(Event) : Slate.ProcessKeyUpEvent(Event);
	}
	APlayerController* Controller = GetPlayerController();
	const UBSLoadingSubsystem* Loading = UBSLoadingSubsystem::Get(this);
	const bool bScreen = Loading && Loading->IsUp();
	const bool bGuard = Loading && Loading->IsInputBlocked();
	// The game's picture hands a mouse press on only while its window is the active one, and a test's window often is
	// not (other games share the desktop). So while the screen's guard is off, and only then, the event is also given
	// to the game as the picture gives it (a second press of a key that is down changes nothing). While the guard is
	// on nothing is helped along: what the guard lets through is the proof. What the game holds is read by
	// `BSLoadingExpect held` a frame later (the game reads its keys once a frame).
	// Given once only: what the application already brought to the game is not given a second time.
	const bool bReached = Controller && Controller->IsInputKeyDown(Which) == bDown;
	const bool bGiven = !bGuard && Controller && !bReached;
	if (bGiven)
	{
		Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingPress: %s goes %s through the application's input (the screen is %s, its guard is %s; the window is %s; the event was taken on the way: %s)%s"), *Key,
		bDown ? TEXT("down") : TEXT("up"), bScreen ? TEXT("up") : TEXT("not up"), bGuard ? TEXT("on") : TEXT("off"), Slate.IsActive() ? TEXT("the active one") : TEXT("not the active one"),
		bTaken ? TEXT("yes") : TEXT("no"), !Controller ? TEXT("; there is no player controller") : bGuard ? TEXT("; with the guard on nothing else was done")
		: bReached ? TEXT("; it reached the game that way, and was not given again") : TEXT("; it did not reach the game that way (the window was not the active one), so with the guard off it was given to the game directly, once"));
}

void UBSLoadingCheats::BSLoadingExpect(const FString& What, const FString& Value)
{
	UBSLoadingSubsystem* Loading = GetLoading();
	if (!Loading)
	{
		return;
	}
	Loading->Prepare();
	const UBSLoadingSettings* Config = UBSLoadingSettings::Get();
	const TArray<FBSLoadingCover>& Covers = Loading->GetCovers();
	FString Key = What;
	FString Rest;
	What.Split(TEXT("."), &Key, &Rest);
	bool bYes = false;
	FString Words;
	auto Number = [&Covers](const FString& Text) { return Text == TEXT("last") ? Covers.Num() - 1 : FCString::Atoi(*Text) - 1; };

	if (Key == TEXT("up"))
	{
		bYes = Loading->IsUp() == (Value == TEXT("yes"));
		Words = FString::Printf(TEXT("the screen is %s"), Loading->IsUp() ? TEXT("up") : TEXT("not up"));
	}
	else if (Key == TEXT("covers"))
	{
		bYes = Covers.Num() == FCString::Atoi(*Value);
		Words = FString::Printf(TEXT("the screen was up %d times"), Covers.Num());
	}
	else if (Key == TEXT("ready"))
	{
		const int32 Index = Number(Rest);
		if (Covers.IsValidIndex(Index))
		{
			const FBSLoadingCover& Was = Covers[Index];
			bYes = Was.bGone && Was.bLiftedReady == (Value != TEXT("no"));
			Words = FString::Printf(TEXT("'%s': the screen was up until the world was ready: %s; up %.1f s, whole %.1f s%s; %s"), *Was.Reason,
				!Was.bGone ? TEXT("it is still up") : Was.bLiftedReady ? TEXT("so it was") : Was.bShownOnly ? TEXT("it was only shown") : TEXT("NO, it lifted after the longest wait"),
				Was.UpSeconds, Was.WholeSeconds, Was.bLiftedReady ? *FString::Printf(TEXT(", ready %.1f s after it was whole"), Was.ReadyAfter) : *FString::Printf(TEXT(", not ready: %s"), *Was.NotReady), *Was.Measures);
		}
		else
		{
			Words = FString::Printf(TEXT("the screen was up %d times: there is no number %s"), Covers.Num(), *Rest);
		}
	}
	else if (Key == TEXT("reason"))
	{
		const int32 Index = Number(Rest);
		const FString Wanted = Value.Replace(TEXT("_"), TEXT(" "));
		bYes = Covers.IsValidIndex(Index) && Covers[Index].Reason.Contains(Wanted);
		Words = FString::Printf(TEXT("the screen came for '%s'"), Covers.IsValidIndex(Index) ? *Covers[Index].Reason : TEXT("nothing: there is no such number"));
	}
	else if (Key == TEXT("minimum"))
	{
		float Shortest = TNumericLimits<float>::Max();
		for (const FBSLoadingCover& Was : Covers)
		{
			if (Was.bGone)
			{
				Shortest = FMath::Min(Shortest, Was.WholeSeconds);
			}
		}
		bYes = Covers.Num() > 0 && Shortest >= FMath::Min(Config->MinSeconds, 1.f) - 0.05f;
		Words = FString::Printf(TEXT("of %d times the shortest the screen was whole is %.2f s (never under %.1f)"), Covers.Num(), Covers.Num() > 0 ? Shortest : 0.f, FMath::Min(Config->MinSeconds, 1.f));
	}
	else if (Key == TEXT("messages"))
	{
		const bool bOff = !GAreScreenMessagesEnabled;
		bYes = bOff == (Value != TEXT("on"));
		Words = FString::Printf(TEXT("the engine's own on-screen lines are %s (GAreScreenMessagesEnabled %d; this run %s)"), bOff ? TEXT("off") : TEXT("on"), GAreScreenMessagesEnabled ? 1 : 0,
			Loading->AreEngineMessagesOff() ? TEXT("keeps them off") : TEXT("leaves them as they are"));
	}
	else if (Key == TEXT("lines"))
	{
		bYes = Loading->NumLines() >= FCString::Atoi(*Value);
		Words = FString::Printf(TEXT("the screen has %d lines to choose from"), Loading->NumLines());
	}
	else if (Key == TEXT("stills"))
	{
		bYes = Loading->NumStillsFound() >= FCString::Atoi(*Value);
		Words = FString::Printf(TEXT("%d stills are named in the settings, %d are there to be read"), Loading->NumStills(), Loading->NumStillsFound());
	}
	else if (Key == TEXT("norepeat"))
	{
		int32 SameLine = 0, SameStill = 0;
		for (int32 Index = 1; Index < Covers.Num(); ++Index)
		{
			SameLine += Covers[Index].LineIndex == Covers[Index - 1].LineIndex ? 1 : 0;
			SameStill += (Covers[Index].StillIndex == Covers[Index - 1].StillIndex && Covers[Index].StillIndex != INDEX_NONE) ? 1 : 0;
		}
		const bool bStills = Loading->NumStillsFound() < 2 || SameStill == 0;
		bYes = Covers.Num() >= 2 && SameLine == 0 && bStills;
		Words = FString::Printf(TEXT("of %d times running the same line came twice %d times, the same still %d times (%d stills to choose from)"), Covers.Num(), SameLine, SameStill, Loading->NumStillsFound());
	}
	else if (Key == TEXT("held"))
	{
		// What the camera and the movement ask (BSPlayerController.cpp): which of these does the game take for down?
		static const FKey Asked[] = { EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton, EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::Q, EKeys::E,
			EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::SpaceBar, EKeys::LeftShift };
		const APlayerController* Controller = GetPlayerController();
		TArray<FString> Held;
		for (const FKey& One : Asked)
		{
			if (Controller && Controller->IsInputKeyDown(One))
			{
				Held.Add(One.ToString());
			}
		}
		// Without a player controller nothing can be held, and nothing is proven: that is a NO.
		bYes = Controller && (Held.Num() == 0) == (Value != TEXT("some"));
		Words = !Controller ? FString(TEXT("there is no player controller to ask"))
			: FString::Printf(TEXT("the game holds %s for down (the screen is %s)"), Held.Num() > 0 ? *FString::Join(Held, TEXT(", ")) : TEXT("no key and no mouse button"),
			Loading->IsUp() ? TEXT("up") : TEXT("not up"));
	}
	else if (Key == TEXT("pieces"))
	{
		// The logo, the rule and the plate's edge were pictures that could be drawn when the screen came (not their stand-ins).
		const int32 Index = Number(Rest);
		bYes = Covers.IsValidIndex(Index) && Covers[Index].bPiecesWhole == (Value != TEXT("no"));
		Words = Covers.IsValidIndex(Index) ? FString::Printf(TEXT("'%s': %s"), *Covers[Index].Reason, *Covers[Index].Pieces)
			: FString::Printf(TEXT("the screen was up %d times: there is no number %s"), Covers.Num(), *Rest);
	}
	else if (Key == TEXT("guard"))
	{
		bYes = Loading->IsInputBlocked() == (Value == TEXT("on"));
		Words = FString::Printf(TEXT("the screen's guard on keys and clicks is %s (the screen is %s)"), Loading->IsInputBlocked() ? TEXT("on") : TEXT("off"), Loading->IsUp() ? TEXT("up") : TEXT("not up"));
	}
	else if (Key == TEXT("lifting"))
	{
		bYes = Loading->IsLifting() == (Value != TEXT("no"));
		Words = FString::Printf(TEXT("the screen %s"), Loading->IsLifting() ? TEXT("fades out now") : Loading->IsUp() ? TEXT("is up and not fading out") : TEXT("is not up"));
	}
	else if (Key == TEXT("place"))
	{
		const int32 Index = Number(Rest);
		// place.2 Valley_Gate: that place; some: any place at all; none: no place.
		const FString Wanted = Value == TEXT("none") ? FString() : Value.Replace(TEXT("_"), TEXT(" "));
		bYes = Covers.IsValidIndex(Index) && (Value == TEXT("some") ? !Covers[Index].Place.IsEmpty() : Covers[Index].Place.Equals(Wanted, ESearchCase::IgnoreCase));
		Words = Covers.IsValidIndex(Index)
			? FString::Printf(TEXT("'%s': the screen named %s"), *Covers[Index].Reason, Covers[Index].Place.IsEmpty() ? TEXT("no place")
				: *FString::Printf(TEXT("'%s'%s"), *Covers[Index].Place, Covers[Index].Region.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" in '%s'"), *Covers[Index].Region)))
			: FString::Printf(TEXT("the screen was up %d times: there is no number %s"), Covers.Num(), *Rest);
	}
	else if (Key == TEXT("logo"))
	{
		// logo.2 logo_woo_g: the logo that screen drew (logo_woo_g, logo_woo_a, logo_title, or letters).
		const int32 Index = Number(Rest);
		bYes = Covers.IsValidIndex(Index) && Covers[Index].Logo.Equals(Value, ESearchCase::IgnoreCase);
		Words = Covers.IsValidIndex(Index) ? FString::Printf(TEXT("'%s': the logo drawn was %s"), *Covers[Index].Reason, Covers[Index].Logo.IsEmpty() ? TEXT("not decided") : *Covers[Index].Logo)
			: FString::Printf(TEXT("the screen was up %d times: there is no number %s"), Covers.Num(), *Rest);
	}
	else if (Key == TEXT("bar"))
	{
		// bar.1 clock: as the level came in under that screen the bar stood at least where its clock puts it after the load's
		// seconds (less 8 points), and above zero after a second's load:
		// a bar that stood still fails (the reviewer's read of wave 1: "clock settings" alone passed with a frozen bar).
		const int32 Index = Number(Rest);
		if (Covers.IsValidIndex(Index) && Covers[Index].BarAtLevel >= 0.f)
		{
			const FBSLoadingCover& Was = Covers[Index];
			// FBSLoadingLook::BarAt: towards LoadShare on the clock, slower and slower (1 - e^(-2t)); a floor the measures
			// gave before the load may hold it higher.
			const float Clock = FMath::Max(Was.BarClockSeconds, 1.f);
			const float Wanted = Was.BarLoadShare * (1.f - FMath::Exp(-2.f * Was.LevelLoadSeconds / Clock));
			bYes = Was.BarAtLevel >= Wanted - 0.08f && (Was.LevelLoadSeconds < 1.f || Was.BarAtLevel > 0.01f);
			Words = FString::Printf(TEXT("'%s': the bar stood at %.0f percent as the level came in after %.1f s of its clock of %.0f s (the clock puts it at %.0f)"),
				*Was.Reason, Was.BarAtLevel * 100.f, Was.LevelLoadSeconds, Clock, Wanted * 100.f);
		}
		else
		{
			Words = Covers.IsValidIndex(Index) ? FString::Printf(TEXT("'%s': no level came in under it"), *Covers[Index].Reason)
				: FString::Printf(TEXT("the screen was up %d times: there is no number %s"), Covers.Num(), *Rest);
		}
	}
	else if (Key == TEXT("barmoved"))
	{
		// barmoved.1 yes: under that screen (gone by now) the bar was drawn farther than at the paint before at least
		// twice and never less far, and stood farther at its last paint than at its first: two paints that show progress.
		// barmoved.1 load: the same between paints of the engine's loading thread alone, while the level loaded and
		// the game's own thread stood (the slow part of a load). A bar that stood still, or one sample, fails.
		const int32 Index = Number(Rest);
		if (Covers.IsValidIndex(Index))
		{
			const FBSLoadingCover& Was = Covers[Index];
			const int32 Farther = Value == TEXT("load") ? Was.BarMovieRises : Was.BarRises;
			bYes = Was.bGone && Farther >= 2 && Was.BarFalls == 0 && Was.BarLast > Was.BarFirst;
			Words = FString::Printf(TEXT("'%s': the bar was drawn %d times, at %.1f percent first and %.1f last; farther than at the paint before %d times (%d between paints of the engine's loading thread), less far %d times%s"),
				*Was.Reason, Was.BarPaints, FMath::Max(Was.BarFirst, 0.f) * 100.f, FMath::Max(Was.BarLast, 0.f) * 100.f, Was.BarRises, Was.BarMovieRises, Was.BarFalls, Was.bGone ? TEXT("") : TEXT("; the screen is still up: ask when it is gone"));
		}
		else
		{
			Words = FString::Printf(TEXT("the screen was up %d times: there is no number %s"), Covers.Num(), *Rest);
		}
	}
	else if (Key == TEXT("nohero"))
	{
		// nohero yes: at least one screen came while the player's hero was known to be another than the stills' hero,
		// and none of those showed a still with the stills' hero in it (UBSLoadingSettings::HeroStills).
		int32 Other = 0, Wrong = 0, WithHero = 0;
		for (const FBSLoadingCover& Was : Covers)
		{
			Other += Was.bHeroOther ? 1 : 0;
			Wrong += Was.bHeroOther && Was.bHeroStill ? 1 : 0;
			WithHero += Was.bHeroStill ? 1 : 0;
		}
		bYes = Other > 0 && Wrong == 0;
		Words = FString::Printf(TEXT("of %d screens %d came while the player's hero was another than the stills' own, and %d of those showed a still with the stills' hero; %d screens in all showed him"), Covers.Num(), Other, Wrong, WithHero);
	}
	else if (Key == TEXT("clock"))
	{
		// clock 45: so many seconds; clock settings: the one the settings give this kind of game (cooked or not).
		const float Wanted = Value == TEXT("settings") ? (FPlatformProperties::RequiresCookedData() ? Config->BarLoadSecondsCooked : Config->BarLoadSeconds) : FCString::Atof(*Value);
		bYes = FMath::IsNearlyEqual(Loading->GetBarClockSeconds(), Wanted, 0.05f);
		Words = FString::Printf(TEXT("the bar's clock while a level loads is %.1f s (%s game)"), Loading->GetBarClockSeconds(),
			FPlatformProperties::RequiresCookedData() ? TEXT("a cooked") : TEXT("the editor binaries'"));
	}
	else if (Key == TEXT("movie"))
	{
		int32 Drawn = 0;
		for (const FBSLoadingCover& Was : Covers)
		{
			Drawn += Was.MoviePaints;
		}
		bYes = (Drawn > 0) == (Value != TEXT("no"));
		Words = FString::Printf(TEXT("the engine's loading thread drew the screen %d times while a level loaded"), Drawn);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoadingExpect: '%s' is nothing this command knows"), *What);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadingExpect %s %s: %s: yes"), *What, *Value, *Words);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoadingExpect %s %s: %s: NO"), *What, *Value, *Words);
	}
}
