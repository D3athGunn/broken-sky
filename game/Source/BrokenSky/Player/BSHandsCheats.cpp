// A player's hands for tests (the fixes of 14 Dec 2026, piece B: the walk and the camera that go by themselves). The words
// press and let go keys and mouse buttons through Slate, as Windows hands them over, as many in one frame as a long frame
// holds, and keep their own book of what the hands really hold. Whatever the game takes for held beyond that is stuck.
#include "BSHeroPawn.h"
#include "BSKeyMap.h"
#include "BSKeyWatch.h"
#include "BSPlayerKeys.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EnhancedPlayerInput.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Math/RandomStream.h"
#include "Widgets/SViewport.h"

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
namespace BSHandsLocal
{
	/** What the hands hold now: keys and mouse buttons. */
	TSet<FKey> Holding;
	/** False while another program has the keyboard: what is let go then, the game never hears of. */
	bool bHere = true;

	APlayerController* Player(const UWorld* World)
	{
		return World ? World->GetFirstPlayerController() : nullptr;
	}

	void SendKey(const FKey& Key, bool bDown, bool bRepeat)
	{
		const uint32* KeyCode = nullptr;
		const uint32* CharCode = nullptr;
		FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
		const FKeyEvent Event(Key, FModifierKeysState(), 0, bRepeat, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
		FSlateApplication& Slate = FSlateApplication::Get();
		bDown ? Slate.ProcessKeyDownEvent(Event) : Slate.ProcessKeyUpEvent(Event);
	}

	void SendButton(const FKey& Button, bool bDown)
	{
		const TSharedPtr<SViewport> Picture = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameViewportWidget() : nullptr;
		if (!Picture.IsValid())
		{
			return;
		}
		// (Over the world, right of the middle: no window of the game's opens there by itself.)
		const FGeometry& Place = Picture->GetCachedGeometry();
		const FVector2f At(Place.LocalToAbsolute(Place.GetLocalSize() * FVector2f(0.62f, 0.42f)));
		TSet<FKey> Down;
		for (const FKey& Key : Holding)
		{
			if (Key.IsMouseButton())
			{
				Down.Add(Key);
			}
		}
		const FPointerEvent Event(0, 0, At, At, Down, Button, 0.f, FModifierKeysState());
		FSlateApplication& Slate = FSlateApplication::Get();
		bDown ? Slate.ProcessMouseButtonDownEvent(nullptr, Event) : Slate.ProcessMouseButtonUpEvent(Event);
	}

	/**
	 * One thing the hands do: down:<key>, up:<key>, tap:<key>, repeat:<key>, sleep:<seconds>; away and back: another program
	 * has the keyboard; lose:<key>: the key is let go and nobody tells the game (an overlay took it, or Windows had given
	 * the window up as hung).
	 */
	bool Do(const FString& What)
	{
		FString Word = What, Name;
		What.Split(TEXT(":"), &Word, &Name);
		if (Word == TEXT("away") || Word == TEXT("back"))
		{
			bHere = Word == TEXT("back");
			FSlateApplication::Get().OnApplicationActivationChanged(bHere);
			return true;
		}
		if (Word == TEXT("sleep"))
		{
			FPlatformProcess::Sleep(FMath::Clamp(FCString::Atof(*Name), 0.f, 5.f));
			return true;
		}
		const FKey Key{ FName(*Name) };
		if (!Key.IsValid())
		{
			return false;
		}
		const bool bMouse = Key.IsMouseButton();
		if (Word == TEXT("down") || Word == TEXT("tap"))
		{
			Holding.Add(Key);
			if (bHere)
			{
				bMouse ? SendButton(Key, true) : SendKey(Key, true, false);
			}
		}
		if (Word == TEXT("lose"))
		{
			Holding.Remove(Key);
			return true;
		}
		if (Word == TEXT("repeat") && bHere && !bMouse)
		{
			SendKey(Key, true, true);
		}
		if (Word == TEXT("up") || Word == TEXT("tap"))
		{
			Holding.Remove(Key);
			if (bHere)
			{
				bMouse ? SendButton(Key, false) : SendKey(Key, false, false);
			}
		}
		return Word == TEXT("down") || Word == TEXT("up") || Word == TEXT("tap") || Word == TEXT("repeat");
	}

	FString Names(const TArray<FKey>& Keys)
	{
		FString Out;
		for (const FKey& Key : Keys)
		{
			Out += (Out.IsEmpty() ? TEXT("") : TEXT("+")) + Key.ToString();
		}
		return Out.IsEmpty() ? FString(TEXT("none")) : Out;
	}

	/** Every key and button the game takes for held although no finger is on it. */
	TArray<FKey> Stuck(const APlayerController& Controller)
	{
		TArray<FKey> Out;
		if (Controller.PlayerInput)
		{
			static const TArray<FKey> All = []() { TArray<FKey> Keys; EKeys::GetAllKeys(Keys); return Keys.FilterByPredicate([](const FKey& Key) { return Key.IsDigital() && Key != EKeys::AnyKey && !Key.IsGamepadKey() && !Key.IsTouch(); }); }();
			for (const FKey& Key : All)
			{
				if (Controller.PlayerInput->IsPressed(Key) && !Holding.Contains(Key))
				{
					Out.Add(Key);
				}
			}
		}
		return Out;
	}

	/** The key map's actions that are on although no finger is on their keys. */
	FString StuckActions(const APlayerController& Controller)
	{
		FString Out;
		const UBSKeyMap* Map = UBSKeyMap::Get(&Controller);
		for (const FBSKeyInfo& Info : UBSKeyMap::Infos())
		{
			if (Map && Map->IsDown(&Controller, Info.Key) && !Holding.Contains(Map->KeyOf(Info.Key, 0)) && !Holding.Contains(Map->KeyOf(Info.Key, 1)))
			{
				Out += (Out.IsEmpty() ? TEXT("") : TEXT("+")) + FString(Info.Id);
			}
		}
		return Out.IsEmpty() ? FString(TEXT("none")) : Out;
	}

	/** The game's watch over the keys (BSKeyWatch.h) asks these hands from now on, as it asks Windows for a person's. */
	void UseHands(const UWorld* World)
	{
		if (FBSKeyWatch::Hands.Whose.Get() != Player(World))
		{
			Holding.Reset();   // (another game's hands, in an editor that plays again)
			bHere = true;
			FBSKeyWatch::Hands = { Player(World), [](const FKey& Key) { return Holding.Contains(Key); } };
		}
	}

	void CommandDo(const TArray<FString>& Args, UWorld* World)
	{
		if (!Player(World) || !FSlateApplication::IsInitialized() || Args.Num() == 0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHandsDo: NO, want things to do in one frame, in a game with a window: down:D up:D tap:Enter repeat:D away back sleep:0.5"));
			return;
		}
		UseHands(World);
		for (const FString& Each : Args)
		{
			UE_CLOG(!Do(Each), LogBrokenSky, Error, TEXT("BSHandsDo: NO, what is '%s'?"), *Each);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSHandsDo: %s, in one frame; the hands hold %s"), *FString::Join(Args, TEXT(" ")), *Names(Holding.Array()));
	}

	/** One line of how the hero and the camera are: the frame series of a test. */
	FString Moment(const APlayerController& Controller)
	{
		const APawn* Hero = Controller.GetPawn();
		const FVector At = Hero ? Hero->GetActorLocation() : FVector::ZeroVector;
		return FString::Printf(TEXT("hero x=%.0f y=%.0f speed=%.0f facing=%.1f camera_yaw=%.1f; the hands hold %s; held by nobody: keys %s, actions %s"), At.X, At.Y, Hero ? Hero->GetVelocity().Size2D() : 0.0,
			Hero ? Hero->GetActorRotation().Yaw : 0.0, FRotator::NormalizeAxis(Controller.GetControlRotation().Yaw), *Names(Holding.Array()), *Names(Stuck(Controller)), *StuckActions(Controller));
	}

	/** BSHandsTrace <key> <frames>: frame by frame, what the engine's input makes of a key and of the actions on it. */
	void CommandTrace(const TArray<FString>& Args, UWorld* World)
	{
		if (!Player(World) || Args.Num() < 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHandsTrace: NO, want <key> <frames>"));
			return;
		}
		const FKey Key{ FName(*Args[0]) };
		TSharedRef<int32> Left = MakeShared<int32>(FCString::Atoi(*Args[1]));
		TSharedRef<FString> Was = MakeShared<FString>();
		TWeakObjectPtr<UWorld> Weak(World);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float)
		{
			const APlayerController* Now = Player(Weak.Get());
			const UEnhancedPlayerInput* Input = Now ? Cast<UEnhancedPlayerInput>(Now->PlayerInput) : nullptr;
			const UBSKeyMap* Map = UBSKeyMap::Get(Now);
			if (!Input || !Map)
			{
				return false;
			}
			FString Is = FString::Printf(TEXT("%s is %s%s, the picture %s the keyboard"), *Key.ToString(), Input->IsPressed(Key) ? TEXT("down") : TEXT("up"), Input->IsKeyIgnored(Key) ? TEXT(" and ignored") : TEXT(""),
				GEngine->GameViewport && GEngine->GameViewport->GetGameViewportWidget().IsValid() && GEngine->GameViewport->GetGameViewportWidget()->HasKeyboardFocus() ? TEXT("has") : TEXT("has not"));
			for (const FBSKeyInfo& Info : UBSKeyMap::Infos())
			{
				if (Map->KeyOf(Info.Key, 0) == Key || Map->KeyOf(Info.Key, 1) == Key)
				{
					const FInputActionInstance* Data = Input->FindActionInstanceData(Map->GetAction(Info.Key));
					Is += FString::Printf(TEXT("; %s is %s, its last event %s"), Info.Id, Map->IsDown(Now, Info.Key) ? TEXT("on") : TEXT("off"), Data ? *UEnum::GetValueAsString(Data->GetTriggerEvent()) : TEXT("none"));
				}
			}
			if (Is != *Was)
			{
				*Was = Is;
				UE_LOG(LogBrokenSky, Display, TEXT("BSHandsTrace: frame %llu: %s"), GFrameCounter, *Is);
			}
			return --*Left > 0;
		}));
	}

	/** BSHandsExpectFree <seconds>: the hands hold nothing, and so nothing goes on by itself over the next seconds. */
	void CommandExpectFree(const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* Controller = Player(World);
		if (!Controller || !Controller->GetPawn() || Holding.Num() > 0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHandsExpectFree: NO, %s"), Holding.Num() > 0 ? TEXT("the hands still hold something: not a question yet") : TEXT("no hero"));
			return;
		}
		const double Ends = World->GetTimeSeconds() + (Args.Num() > 0 ? FMath::Max(FCString::Atof(*Args[0]), 0.1f) : 2.f);
		const FVector From = Controller->GetPawn()->GetActorLocation();
		TSharedRef<double> Far = MakeShared<double>(0.0);          // the furthest he was from there at any moment
		TSharedRef<FString> Seen = MakeShared<FString>();          // what was held by nobody at any moment
		TSharedRef<double> Turned = MakeShared<double>(0.0);
		TSharedRef<double> Was = MakeShared<double>(Controller->GetControlRotation().Yaw);
		TSharedRef<double> Next = MakeShared<double>(0.0);
		TWeakObjectPtr<UWorld> Weak(World);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float)
		{
			const APlayerController* Now = Player(Weak.Get());
			if (!Now || !Now->GetPawn())
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSHandsExpectFree: NO, the hero is gone"));
				return false;
			}
			const double Yaw = Now->GetControlRotation().Yaw;
			*Turned += FMath::Abs(FRotator::NormalizeAxis(Yaw - *Was));
			*Was = Yaw;
			*Far = FMath::Max(*Far, FVector::Dist2D(From, Now->GetPawn()->GetActorLocation()));
			const FString Keys = Names(Stuck(*Now)), Actions = StuckActions(*Now);
			if (Seen->IsEmpty() && (Keys != TEXT("none") || Actions != TEXT("none")))
			{
				*Seen = FString::Printf(TEXT("keys %s, actions %s"), *Keys, *Actions);
			}
			const double Seconds = Weak->GetTimeSeconds();
			if (Seconds >= *Next)
			{
				*Next = Seconds + 0.25;
				UE_LOG(LogBrokenSky, Display, TEXT("BSHands: %s"), *Moment(*Now));
			}
			if (Seconds < Ends)
			{
				return true;
			}
			if (*Far < 40.0 && *Turned < 2.0 && Seen->IsEmpty())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSHandsExpectFree: yes, he was never further than %.0f cm away, the camera turned %.1f degrees, and nothing was held by nobody"), *Far, *Turned);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSHandsExpectFree: NO, with no finger on a key he went %.0f cm and the camera turned %.1f degrees; held by nobody: %s"), *Far, *Turned, Seen->IsEmpty() ? TEXT("nothing") : **Seen);
			}
			return false;
		}));
	}

	/** BSHandsExpectWalks: the hands hold a key, and he walks. */
	void CommandExpectWalks(const TArray<FString>&, UWorld* World)
	{
		const APlayerController* Controller = Player(World);
		const bool bYes = Controller && Controller->GetPawn() && Holding.Num() > 0 && Controller->GetPawn()->GetVelocity().Size2D() > 100.0;
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSHandsExpectWalks: yes, %s"), *Moment(*Controller));
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSHandsExpectWalks: NO, %s"), Controller ? *Moment(*Controller) : TEXT("no player"));
	}

	/**
	 * BSHandsFuzz <seed> <events> [keys | all]: random hands. They walk, turn and fight with the mouse, open and close the chat and
	 * the windows, go to another program and come back; now and then many of these fall into one frame, as in a long one. What is
	 * held by nobody for half a second is stuck: the last things done are written down, all is let go, and it goes on (a release
	 * that never comes is found by the watch within a quarter of a second).
	 */
	void CommandFuzz(const TArray<FString>& Args, UWorld* World)
	{
		if (!Player(World) || !FSlateApplication::IsInitialized() || Args.Num() < 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHandsFuzz: NO, want <seed> <events>, in a game with a window"));
			return;
		}
		UseHands(World);
		struct FState
		{
			FRandomStream Random;
			int32 Left = 0, Done = 0, Found = 0, Frame = 0, Settle = 0;
			double StuckSince = 0.0, Longest = 0.0, Ends = 0.0;
			TArray<FString> Last;
			TMap<FString, int32> Kinds;
		};
		TSharedRef<FState> S = MakeShared<FState>();
		S->Random.Initialize(FCString::Atoi(*Args[0]));
		S->Left = FMath::Max(FCString::Atoi(*Args[1]), 1);
		TSharedRef<bool> bOver = MakeShared<bool>(false);
		TWeakObjectPtr<UWorld> Weak(World);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S, Weak, bOver](float)
		{
			static const FKey Walks[] = { EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::Q, EKeys::E, EKeys::Left, EKeys::Right, EKeys::LeftShift };
			static const FKey Opens[] = { EKeys::Enter, EKeys::Escape, EKeys::B, EKeys::M, EKeys::C, EKeys::L, EKeys::P, EKeys::Tab };
			APlayerController* Controller = Player(Weak.Get());
			if (!Controller || !Controller->GetPawn())
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSHandsFuzz: NO, the hero is gone after %d things; the last: %s"), S->Done, *FString::Join(S->Last, TEXT(" ")));
				*bOver = true;
				return false;
			}
			if (++S->Frame % 600 == 0)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSHandsFuzz: frame %d, %d things done, %d left, stuck %d times; the last: %s"), S->Frame, S->Done, S->Left, S->Found, *FString::Join(S->Last, TEXT(" ")));
			}
			// ---- is something held by nobody?
			const TArray<FKey> Held = Stuck(*Controller);
			const FString Actions = StuckActions(*Controller);
			const double Seconds = FPlatformTime::Seconds();
			S->StuckSince = (Held.Num() == 0 && Actions == TEXT("none")) ? 0.0 : S->StuckSince > 0.0 ? S->StuckSince : Seconds;
			S->Longest = FMath::Max(S->Longest, S->StuckSince > 0.0 ? Seconds - S->StuckSince : 0.0);
			if (S->StuckSince > 0.0 && Seconds - S->StuckSince > 0.5)
			{
				++S->Found;
				const FString Keys = Names(Held);
				S->Kinds.FindOrAdd(Keys + TEXT(" / ") + Actions) += 1;
				UE_CLOG(S->Found <= 12, LogBrokenSky, Display, TEXT("BSHandsFuzz: STUCK %d: keys %s, actions %s; the last things done: %s"), S->Found, *Keys, *Actions, *FString::Join(S->Last, TEXT(" ")));
				Controller->FlushPressedKeys();
				S->StuckSince = 0.0;
				S->Settle = 8;   // (a frame or two for the flush)
				if (S->Found >= 12)
				{
					S->Left = 0;   // enough is known
					S->Settle = 0;
				}
			}
			if (S->Settle > 0)
			{
				--S->Settle;
				return true;
			}
			// ---- the hands: mostly one thing in some frames, now and then many in one.
			int32 Things = S->Random.FRand() < 0.35f ? 1 : 0;
			if (S->Random.FRand() < 0.04f)
			{
				Things = S->Random.RandRange(3, 9);
			}
			for (int32 n = 0; n < Things && S->Left > 0; ++n)
			{
				FString What;
				const float Dice = S->Random.FRand();
				if (!bHere)
				{
					What = Dice < 0.5f ? TEXT("back") : TEXT("");
				}
				else if (Dice < 0.04f)
				{
					What = TEXT("away");
				}
				else if (Dice < 0.07f && Holding.Num() > 0)
				{
					const FKey Key = Holding.Array()[S->Random.RandHelper(Holding.Num())];
					What = (Key.IsMouseButton() ? TEXT("up:") : TEXT("lose:")) + Key.ToString();
				}
				else if (Dice < 0.22f)
				{
					What = TEXT("tap:") + Opens[S->Random.RandHelper(UE_ARRAY_COUNT(Opens))].ToString();
				}
				else if (Dice < 0.34f)
				{
					const FKey Button = S->Random.FRand() < 0.5f ? EKeys::LeftMouseButton : EKeys::RightMouseButton;
					What = (Holding.Contains(Button) ? TEXT("up:") : TEXT("down:")) + Button.ToString();
				}
				if (What.IsEmpty())
				{
					const FKey Key = Walks[S->Random.RandHelper(UE_ARRAY_COUNT(Walks))];
					const bool bIs = Holding.Contains(Key);
					What = (bIs ? (S->Random.FRand() < 0.4f ? TEXT("repeat:") : TEXT("up:")) : TEXT("down:")) + Key.ToString();
				}
				Do(What);
				S->Last.Add(FString::Printf(TEXT("%d|%s"), S->Frame, *What));
				if (S->Last.Num() > 16)
				{
					S->Last.RemoveAt(0);
				}
				++S->Done;
				--S->Left;
			}
			if (S->Left > 0)
			{
				return true;
			}
			// ---- everything is let go, the game has the keyboard again, and for a second more nothing may stay held.
			if (S->Ends == 0.0)
			{
				if (!bHere)
				{
					Do(TEXT("back"));
				}
				for (const FKey& Key : Holding.Array())
				{
					Do(TEXT("up:") + Key.ToString());
				}
				S->Ends = Seconds + 1.0;
			}
			if (Seconds < S->Ends)
			{
				return true;
			}
			FString Kinds;
			for (const TPair<FString, int32>& Each : S->Kinds)
			{
				Kinds += FString::Printf(TEXT("; %d x %s"), Each.Value, *Each.Key);
			}
			UE_CLOG(S->Found == 0, LogBrokenSky, Display, TEXT("BSHandsFuzz: yes, %d things done in %d frames, and nothing was held by nobody for longer than %.2f s"), S->Done, S->Frame, S->Longest);
			UE_CLOG(S->Found > 0, LogBrokenSky, Error, TEXT("BSHandsFuzz: NO, %d things done in %d frames, %d times something was held by nobody%s"), S->Done, S->Frame, S->Found, *Kinds);
			*bOver = true;
			return false;
		}));
		if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Player(World)))
		{
			Keys->HoldTestUntil([bOver]() { return *bOver; }, 0.f, 900.f, TEXT("BSHandsFuzz"));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GDo(TEXT("BSHandsDo"), TEXT("BSHandsDo <thing> ...: the hands do all of it in one frame: down:D up:D tap:Enter repeat:D away back sleep:0.5 (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandDo));
	FAutoConsoleCommandWithWorldAndArgs GTrace(TEXT("BSHandsTrace"), TEXT("BSHandsTrace <key> <frames>: what the engine's input makes of a key, frame by frame (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandTrace));
	FAutoConsoleCommandWithWorldAndArgs GFree(TEXT("BSHandsExpectFree"), TEXT("BSHandsExpectFree <seconds>: with empty hands nothing goes on by itself (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandExpectFree));
	FAutoConsoleCommandWithWorldAndArgs GWalks(TEXT("BSHandsExpectWalks"), TEXT("BSHandsExpectWalks: the hands hold a key, and he walks (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandExpectWalks));
	FAutoConsoleCommandWithWorldAndArgs GFuzz(TEXT("BSHandsFuzz"), TEXT("BSHandsFuzz <seed> <events>: random hands; whatever is held by nobody is found (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandFuzz));
}
#endif
