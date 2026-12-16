#include "BSKeyCheats.h"

#include "BSKeyMap.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "EnhancedInputComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "SBSHud.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** How often each action started since BSKeysWatch, and the input component the counters are bound on. */
	TMap<int32, int32> Fired;
	/** Where the hero stood at BSKeysMark. (Named after this file: a unity build may put another file's Marked beside
	 *  it, gotcha 233.) */
	FVector KeysMarkedAt = FVector::ZeroVector;
	bool bKeysMarked = false;
	TWeakObjectPtr<UInputComponent> Watched;

	EBSKey ActionOf(const TCHAR* Command, const FString& Id)
	{
		const EBSKey Key = UBSKeyMap::FromId(Id);
		if (Key == EBSKey::Count)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, '%s' is not an action (BSKeysList names them)"), Command, *Id);
		}
		return Key;
	}

	/** Words of a test with underscores for spaces, as they are. */
	FString Spaced(const FString& Words)
	{
		return Words.Replace(TEXT("_"), TEXT(" "));
	}

	/** The open settings window's Controls tab, or an Error. */
	UBSUISubsystem* ControlsOpen(const UObject* Context, const TCHAR* Command)
	{
		UBSUISubsystem* Subsystem = UBSUISubsystem::Get(Context);
		if (!Subsystem || !Subsystem->GetRoot().IsValid() || !FSlateApplication::IsInitialized())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, no interface here"), Command);
			return nullptr;
		}
		if (!Subsystem->GetModel().bSettingsOpen || Subsystem->GetModel().SettingsTab != 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the settings' Controls tab is not open (BSUIWindow settings 1, BSSettingsTab controls)"), Command);
			return nullptr;
		}
		return Subsystem;
	}

	/** A click of a mouse button at a share of the settings window, through Slate. */
	bool ClickSettings(UBSUISubsystem* Subsystem, const FVector2f& Share, const FKey& Button)
	{
		const FBSUIModel& Model = Subsystem->GetModel();
		const FVector2f Drawn = Subsystem->GetStyle().Group(TEXT("win.settings")).Size * Model.Scale;
		const FVector2f Min = (Model.ViewportSize - Drawn) * 0.5f;
		const FVector2f Absolute = Subsystem->GetRoot()->PictureToAbsolute(Min + Drawn * Share);
		FSlateApplication& Slate = FSlateApplication::Get();
		const FPointerEvent Down(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>({ Button }), Button, 0.f, FModifierKeysState());
		const bool bTaken = Slate.ProcessMouseButtonDownEvent(nullptr, Down);
		const FPointerEvent Up(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>(), Button, 0.f, FModifierKeysState());
		Slate.ProcessMouseButtonUpEvent(Up);
		return bTaken;
	}
}

void UBSKeyCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSKeyCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSKeyCheats>(Manager));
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

void UBSKeyCheats::BSKeysList()
{
	if (const UBSKeyMap* Map = UBSKeyMap::Get(this))
	{
		Map->LogKeys(TEXT("asked"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysList: NO, no key map here"));
	}
}

void UBSKeyCheats::BSKeysDefaults()
{
	UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (!Map)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysDefaults: NO, no key map here"));
		return;
	}
	Map->CancelCapture();
	Map->ResetAll();
	UBSKeyMap::SetMouseSpeed(1.f);
	UBSKeyMap::SetMouseYInverted(false);
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysDefaults: every key as the game ships it, the mouse as it is made"));
}

void UBSKeyCheats::BSKeysClick(const FString& Action, int32 Place, int32 Right)
{
	const EBSKey Key = ActionOf(TEXT("BSKeysClick"), Action);
	UBSUISubsystem* Subsystem = Key != EBSKey::Count ? ControlsOpen(this, TEXT("BSKeysClick")) : nullptr;
	if (!Subsystem)
	{
		return;
	}
	FVector2f Share;
	if (!SBSPauseLayer::ControlsKeyShare(Subsystem->GetStyle().Group(TEXT("win.settings")).Size, Key, Place - 1, Share))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysClick: NO, %s has no row in the tab"), *Action);
		return;
	}
	const bool bTaken = ClickSettings(Subsystem, Share, Right != 0 ? EKeys::RightMouseButton : EKeys::LeftMouseButton);
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysClick: %s place %d, the %s button, at %.3f, %.3f of the window: %s"), *Action, Place, Right != 0 ? TEXT("right") : TEXT("left"),
		Share.X, Share.Y, bTaken ? TEXT("taken") : TEXT("taken by nothing"));
}

void UBSKeyCheats::BSKeysClickReset()
{
	UBSUISubsystem* Subsystem = ControlsOpen(this, TEXT("BSKeysClickReset"));
	if (!Subsystem)
	{
		return;
	}
	const FVector2f Share = SBSPauseLayer::ControlsResetShare(Subsystem->GetStyle().Group(TEXT("win.settings")).Size);
	const bool bTaken = ClickSettings(Subsystem, Share, EKeys::LeftMouseButton);
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysClickReset: clicked at %.3f, %.3f of the window: %s"), Share.X, Share.Y, bTaken ? TEXT("taken") : TEXT("taken by nothing"));
}

void UBSKeyCheats::BSKeysExpect(const FString& Action, const FString& Key, int32 Place)
{
	const EBSKey Which = ActionOf(TEXT("BSKeysExpect"), Action);
	const UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (Which == EBSKey::Count || !Map)
	{
		return;
	}
	const FKey Is = Map->KeyOf(Which, Place - 1);
	const bool bNone = Key.Equals(TEXT("None"), ESearchCase::IgnoreCase);
	const bool bYes = bNone ? !Is.IsValid() : Is == FKey(FName(*Key));
	const FString IsName = Is.IsValid() ? Is.GetFName().ToString() : FString(TEXT("None"));
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpect %s %s %d: yes"), *Action, *Key, Place);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpect %s %s %d: NO, it is %s"), *Action, *Key, Place, *IsName);
	}
}

void UBSKeyCheats::BSKeysExpectWaiting(const FString& Action)
{
	const UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (!Map)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectWaiting: NO, no key map here"));
		return;
	}
	const FString Is = Map->IsCapturing() ? FString(UBSKeyMap::Info(Map->GetCaptureKey()).Id) : FString(TEXT("none"));
	if (Is.Equals(Action, ESearchCase::IgnoreCase))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectWaiting %s: yes"), *Action);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectWaiting %s: NO, it waits for %s"), *Action, *Is);
	}
}

void UBSKeyCheats::BSKeysExpectRefused(const FString& Action)
{
	const UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (!Map)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectRefused: NO, no key map here"));
		return;
	}
	const FString& Said = Map->GetMessage();
	bool bYes = false;
	if (Action.Equals(TEXT("none"), ESearchCase::IgnoreCase))
	{
		bYes = !Map->IsMessageRefusal();
	}
	else if (Action.Equals(TEXT("kept"), ESearchCase::IgnoreCase))
	{
		// A key the game keeps for itself: refused with the reason, no action named.
		bYes = Map->IsMessageRefusal() && !Said.IsEmpty();
	}
	else
	{
		const EBSKey Which = ActionOf(TEXT("BSKeysExpectRefused"), Action);
		// The line names the action, and that action's button is the one the tab marks.
		bYes = Which != EBSKey::Count && Map->IsMessageRefusal() && Said.Contains(FBSText::Tr(UBSKeyMap::Info(Which).Label)) && Map->GetRefusedHolder() == Which;
	}
	// The line itself is not logged: it is in the player's language, and the log stays English (the text list has it).
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectRefused %s: yes"), *Action);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectRefused %s: NO (a refusal: %s, a line: %s)"), *Action, Map->IsMessageRefusal() ? TEXT("yes") : TEXT("no"), Said.IsEmpty() ? TEXT("none") : TEXT("yes"));
	}
}

void UBSKeyCheats::BSKeysExpectDefaults(int32 Defaults)
{
	const UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (!Map)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectDefaults: NO, no key map here"));
		return;
	}
	const bool bIs = Map->IsAllDefault();
	if (bIs == (Defaults != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectDefaults %d: yes"), Defaults);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectDefaults %d: NO, every key as shipped: %s"), Defaults, bIs ? TEXT("yes") : TEXT("no"));
	}
}

void UBSKeyCheats::BSKeysWatch()
{
	APlayerController* Controller = GetPlayerController();
	UInputComponent* Component = Controller ? Controller->InputComponent.Get() : nullptr;
	Fired.Reset();
	if (!Component || !UBSKeyMap::AsEnhanced(Component))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysWatch: NO, the player's controller has no enhanced input component"));
		return;
	}
	if (Watched.Get() != Component)
	{
		Watched = Component;
		for (const FBSKeyInfo& Row : UBSKeyMap::Infos())
		{
			const int32 Index = static_cast<int32>(Row.Key);
			UBSKeyMap::BindLambda(this, Component, Row.Key, ETriggerEvent::Started, [Index]() { ++Fired.FindOrAdd(Index); });
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysWatch: counting every action's starts from now"));
}

void UBSKeyCheats::BSKeysExpectFired(const FString& Action, int32 Count)
{
	const EBSKey Which = ActionOf(TEXT("BSKeysExpectFired"), Action);
	if (Which == EBSKey::Count)
	{
		return;
	}
	if (!Watched.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectFired: NO, nothing is counted (BSKeysWatch first)"));
		return;
	}
	const int32* Found = Fired.Find(static_cast<int32>(Which));
	const int32 Is = Found ? *Found : 0;
	if (Count < 0 ? Is > 0 : Is == Count)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectFired %s %d: yes (%d)"), *Action, Count, Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectFired %s %d: NO, it started %d times"), *Action, Count, Is);
	}
}

namespace
{
	/** Whether the line names the key as a word of its own, with its case: "I" in "Press I to open it", not in "It". */
	bool NamesKey(const FString& Line, const FString& Key)
	{
		if (Key.IsEmpty())
		{
			return false;
		}
		for (int32 From = 0;;)
		{
			const int32 At = Line.Find(Key, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE)
			{
				return false;
			}
			const int32 End = At + Key.Len();
			const bool bOpen = At == 0 || !FChar::IsAlnum(Line[At - 1]);
			const bool bShut = End >= Line.Len() || !FChar::IsAlnum(Line[End]);
			if (bOpen && bShut)
			{
				return true;
			}
			From = At + 1;
		}
	}
}

void UBSKeyCheats::BSKeysExpectShown(const FString& Where, const FString& Words)
{
	UBSUISubsystem* Subsystem = UBSUISubsystem::Get(this);
	if (!Subsystem)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectShown: NO, no interface here"));
		return;
	}
	const FBSUIModel& Model = Subsystem->GetModel();
	const FString Want = Spaced(Words);
	FString Is;
	bool bYes = false;
	if (Where.StartsWith(TEXT("bar.")))
	{
		const int32 Index = FCString::Atoi(*Where.RightChop(4)) - 1;
		Is = Model.Slots.IsValidIndex(Index) ? Model.Slots[Index].KeyLabel : FString(TEXT("(no such place)"));
		bYes = Is == Want;
	}
	else if (Where == TEXT("mount"))
	{
		Is = Model.MountSlot.KeyLabel;
		bYes = Is == Want;
	}
	else if (Where == TEXT("glider"))
	{
		Is = Model.GliderSlot.KeyLabel;
		bYes = Is == Want;
	}
	else if (Where == TEXT("prompt"))
	{
		Is = Model.PromptKey;
		bYes = Is == Want;
	}
	else if (Where == TEXT("help"))
	{
		// The line itself may be in another language: only whether it names the key is logged.
		bYes = NamesKey(Model.HelpText, FBSText::Tr(Want));
		Is = Model.HelpText.IsEmpty() ? FString(TEXT("no help line")) : (bYes ? Want : FString(TEXT("a line without it")));
	}
	else if (Where == TEXT("glidertip"))
	{
		FBSUITooltip Tip;
		Subsystem->BuildGliderTooltip(Tip);
		Is = TEXT("a tooltip without it");
		for (const FBSUITooltipLine& Line : Tip.Lines)
		{
			if (NamesKey(Line.Text, FBSText::Tr(Want)))
			{
				bYes = true;
				Is = Want;
			}
		}
	}
	else if (Where.StartsWith(TEXT("fill.")))
	{
		Is = UBSKeyMap::FillKeys(this, TEXT("{") + Where.RightChop(5) + TEXT("}"));
		bYes = Is == FBSText::Tr(Want);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectShown: NO, '%s' is not a place (bar.N, mount, glider, prompt, help, glidertip, fill.<Id>)"), *Where);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectShown %s %s: yes"), *Where, *Words);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectShown %s %s: NO, it shows %s"), *Where, *Words, *Is);
	}
}

void UBSKeyCheats::BSKeysExpectWindow(const FString& Window, const FString& State)
{
	const UBSUISubsystem* Subsystem = UBSUISubsystem::Get(this);
	if (!Subsystem || !Subsystem->GetRoot().IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectWindow: NO, no interface here"));
		return;
	}
	bool bOpen = false;
	if (Window == TEXT("chat"))
	{
		const TSharedPtr<SBSChatWindow> Chat = Subsystem->GetRoot()->GetChat();
		bOpen = Chat.IsValid() && Chat->IsInputOpen();
	}
	else if (Window == TEXT("emotes"))
	{
		bOpen = Subsystem->IsEmoteWheelOpen();
	}
	else
	{
		bOpen = Subsystem->IsWindowOpen(FName(*Window));
	}
	const FString Is = bOpen ? TEXT("open") : TEXT("closed");
	if (Is == State)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectWindow %s %s: yes"), *Window, *State);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectWindow %s %s: NO, it is %s"), *Window, *State, *Is);
	}
}

void UBSKeyCheats::BSKeysMouse(float Speed, int32 Invert)
{
	UBSKeyMap::SetMouseSpeed(Speed);
	UBSKeyMap::SetMouseYInverted(Invert != 0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysMouse: speed %.2f, up and down %s"), UBSKeyMap::GetMouseSpeed(), UBSKeyMap::IsMouseYInverted() ? TEXT("inverted") : TEXT("as made"));
}

void UBSKeyCheats::BSKeysExpectMouse(float Speed, int32 Invert)
{
	const float IsSpeed = UBSKeyMap::GetMouseSpeed();
	const bool bIsInverted = UBSKeyMap::IsMouseYInverted();
	if (FMath::IsNearlyEqual(IsSpeed, Speed, 0.01f) && bIsInverted == (Invert != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectMouse %.2f %d: yes"), Speed, Invert);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectMouse %.2f %d: NO, speed %.2f, inverted %s"), Speed, Invert, IsSpeed, bIsInverted ? TEXT("yes") : TEXT("no"));
	}
}

void UBSKeyCheats::BSKeysTextList(const FString& File)
{
	const UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (!Map)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysTextList: NO, no key map here"));
		return;
	}
	const FString Path = Map->WriteTextList(File);
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysTextList: written to %s"), *Path);
}

void UBSKeyCheats::BSKeysMark()
{
	const APlayerController* Controller = GetPlayerController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	bKeysMarked = Pawn != nullptr;
	KeysMarkedAt = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysMark: %s"), bKeysMarked ? *KeysMarkedAt.ToCompactString() : TEXT("no hero"));
}

void UBSKeyCheats::BSKeysExpectMoved(float MinCm, float MaxCm)
{
	const APlayerController* Controller = GetPlayerController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn || !bKeysMarked)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectMoved: NO, %s"), Pawn ? TEXT("no BSKeysMark before") : TEXT("no hero"));
		return;
	}
	const float Moved = static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), KeysMarkedAt));
	if (Moved >= MinCm && (MaxCm < 0.f || Moved <= MaxCm))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSKeysExpectMoved %.0f %.0f: yes (%.0f cm)"), MinCm, MaxCm, Moved);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysExpectMoved %.0f %.0f: NO, it moved %.0f cm"), MinCm, MaxCm, Moved);
	}
}

void UBSKeyCheats::BSKeysAppActive(int32 Active)
{
	UBSKeyMap* Map = UBSKeyMap::Get(this);
	if (!Map)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSKeysAppActive: NO, no key map here"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSKeysAppActive %d (TEST ONLY): the game's window %s the keyboard"), Active, Active != 0 ? TEXT("gains") : TEXT("loses"));
	Map->HandleAppActive(Active != 0);
}
