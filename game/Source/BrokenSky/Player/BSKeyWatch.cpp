#include "BSKeyWatch.h"
#include "BSKeyMap.h"
#include "BrokenSky.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

FBSKeyWatch::FHands FBSKeyWatch::Hands;

namespace
{
	/** Windows is asked ten times a second; a key goes after two answers in a row. */
	const float KeyWatchEvery = 0.1f;

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	TAutoConsoleVariable<int32> CVarBSOldWayKeys(TEXT("bs.OldWay.Keys"), 0,
		TEXT("1: a key that nobody holds any more goes on, as before 14 Dec 2026 (for a picture of before). Tests only."), ECVF_Cheat);
#endif
}

bool FBSKeyWatch::IsOldWay()
{
#if BS_PUBLIC_BUILD
	return false;
#else
	return CVarBSOldWayKeys.GetValueOnGameThread() != 0;
#endif
}

const TArray<FKey>& FBSKeyWatch::Keys()
{
	static const TArray<FKey> All = []()
	{
		TArray<FKey> Every;
		EKeys::GetAllKeys(Every);
		return Every.FilterByPredicate([](const FKey& Key)
		{
			return Key.IsDigital() && Key != EKeys::AnyKey && !Key.IsMouseButton() && !Key.IsGamepadKey() && !Key.IsTouch() && !Key.IsGesture();
		});
	}();
	return All;
}

bool FBSKeyWatch::IsUpForWindows(const FKey& Key)
{
#if PLATFORM_WINDOWS
	const uint32* KeyCode = nullptr;
	const uint32* CharCode = nullptr;
	FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
	// A letter's or a digit's character is its code for Windows too; a sign's depends on the keyboard and is not asked for.
	const bool bPlain = CharCode && ((*CharCode >= 'A' && *CharCode <= 'Z') || (*CharCode >= '0' && *CharCode <= '9'));
	const uint32 Code = KeyCode ? *KeyCode : bPlain ? *CharCode : 0;
	if (Code == 0)
	{
		return false;
	}
	if ((::GetAsyncKeyState(static_cast<int32>(Code)) & 0x8000) != 0)
	{
		WindowsKnows.Add(Key);
		return false;
	}
	return WindowsKnows.Contains(Key);
#else
	return false;
#endif
}

void FBSKeyWatch::TellLeftOn(const APlayerController& Controller, bool bWrite)
{
	const UBSKeyMap* Map = UBSKeyMap::Get(&Controller);
	for (int32 Index = 0; Map && Index < static_cast<int32>(EBSKey::Count); ++Index)
	{
		const EBSKey Key = static_cast<EBSKey>(Index);
		if (!Map->IsLeftOn(&Controller, Key))
		{
			LeftOn.Remove(Key);
		}
		else if (!LeftOn.Contains(Key))
		{
			LeftOn.Add(Key);
			if (bWrite)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSKeys: %s counts as let go, way 1: its action was still on with no key of it down"), *Map->KeyForLog(Map->KeyOf(Key)));
			}
		}
	}
}

void FBSKeyWatch::TellLetGo(const APlayerController& Controller, const FKey& Key, const TCHAR* Way)
{
	bool bAlready = false;
	Told.Add(Key, &bAlready);
	if (!bAlready)
	{
		const UBSKeyMap* Map = UBSKeyMap::Get(&Controller);
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeys: %s let go, %s"), Map ? *Map->KeyForLog(Key) : *Key.ToString(), Way);
	}
}

void FBSKeyWatch::Tick(APlayerController& Controller, float DeltaTime, bool bTest)
{
	// A test's keys are no person's: no window need be the active one, and Windows knows nothing of them.
	const bool bHands = bTest && Hands.Holds && Hands.Whose.Get() == &Controller;
	if (IsOldWay() || !FSlateApplication::IsInitialized() || (!bHands && (bTest || FApp::IsUnattended())))
	{
		return;
	}
	const TArray<FKey> Held = Keys().FilterByPredicate([&Controller](const FKey& Key) { return Controller.IsInputKeyDown(Key); });
	for (auto It = Told.CreateIterator(); It; ++It)
	{
		if (!Held.Contains(*It))
		{
			It.RemoveCurrent();
		}
	}
	if (!FSlateApplication::Get().IsActive())
	{
		// Another program has the keyboard: no key is ours, and no release will come.
		Doubted.Reset();
		TellLeftOn(Controller, true);
		for (const FKey& Key : Held)
		{
			TellLetGo(Controller, Key, TEXT("way 2: it was still down with another program in front"));
		}
		if (!Held.IsEmpty())
		{
			Controller.FlushPressedKeys();
			TellLeftOn(Controller, false);
		}
		return;
	}
	// A key is asked for in every frame until Windows has once called it down: a first short press is not missed.
	for (const FKey& Key : Held)
	{
		if (!bHands && !WindowsKnows.Contains(Key))
		{
			IsUpForWindows(Key);
		}
	}
	SinceAsked += DeltaTime;
	if (SinceAsked < KeyWatchEvery)
	{
		return;
	}
	SinceAsked = 0.f;
	TellLeftOn(Controller, true);
	TSet<FKey> Up;
	for (const FKey& Key : Held)
	{
		if ((bHands ? !Hands.Holds(Key) : IsUpForWindows(Key)))
		{
			if (Doubted.Contains(Key))
			{
				TellLetGo(Controller, Key, TEXT("way 3: nobody holds it, its release never came"));
				Controller.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
			}
			else
			{
				Up.Add(Key);
			}
		}
	}
	Doubted = MoveTemp(Up);
}
