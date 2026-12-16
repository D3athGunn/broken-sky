// The player's keys (task controls-001, 5 Dec 2026): every key a player uses is an Enhanced Input action here, in one
// mapping context made from the player's own keys, and the settings window's Controls tab changes them.

#pragma once

#include "CoreMinimal.h"
#include "EnhancedInputComponent.h"
#include "InputCoreTypes.h"
#include "BSText.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BSKeyMap.generated.h"

class APlayerController;
class UInputAction;
class UInputMappingContext;
class FBSKeyCapture;

/** Every key a player can change. The order is the Controls tab's, group by group. */
enum class EBSKey : uint8
{
	MoveForward, MoveBack, TurnLeft, TurnRight, StrafeLeft, StrafeRight, Jump, AutoRun,
	Slot1, Slot2, Slot3, Slot4, Slot5, Slot6, Slot7, Slot8, Slot9, Slot10, Slot11, Slot12,
	TargetNext,
	Interact, QuestAccept, QuestDecline,
	Mount, Gallop,
	Bag, Map, Character, QuestLog, Skills,
	Chat, ChatCommand, EmoteWheel,
	Count
};

/** The headings of the Controls tab. */
enum class EBSKeyGroup : uint8 { Movement, ActionBar, Targeting, Interaction, MountGlider, Windows, ChatEmotes, Mouse, Count };

/** One key the player can change: its id (saved, logged, never shown), its words, its heading and its two keys as the game ships them. */
struct FBSKeyInfo
{
	EBSKey Key = EBSKey::Count;
	const TCHAR* Id = TEXT("");
	const TCHAR* Label = TEXT("");
	EBSKeyGroup Group = EBSKeyGroup::Movement;
	FKey Default[2];
	/** A line for the row's tooltip; empty for none. */
	const TCHAR* Note = TEXT("");
};

/** A row the Controls tab shows greyed: the player cannot change it, and its tooltip says why. */
struct FBSFixedKey
{
	const TCHAR* Label = TEXT("");
	/** What the row shows for its key: a key's name, or a line ("Both mouse buttons"). Follows a changeable key when Follows is set. */
	const TCHAR* Keys = TEXT("");
	EBSKey Follows = EBSKey::Count;
	/** Shift held with the followed key (the target before). */
	bool bShiftWith = false;
	EBSKeyGroup Group = EBSKeyGroup::Movement;
	const TCHAR* Why = TEXT("");
};

/** What became of a key offered for a place. */
enum class EBSKeyChange : uint8 { Done, Same, Taken, Reserved, Cancelled };

/** What the player chose for his keys and his mouse. Kept per user (Saved/Config/.../GameUserSettings.ini), never in the project's files. */
UCLASS(Config = GameUserSettings)
class BROKENSKY_API UBSKeyUserSettings : public UObject
{
	GENERATED_BODY()

public:
	static UBSKeyUserSettings* Get() { return GetMutableDefault<UBSKeyUserSettings>(); }

	/** One line for each key the player changed: "Bag=I,None". A key he never changed is not written, so a new build's default reaches him. */
	UPROPERTY(Config)
	TArray<FString> Keys;

	/** How fast the mouse turns the camera: 0.25 to 2, 1 as the game is made. */
	UPROPERTY(Config)
	float MouseSpeed = 1.f;

	/** The mouse moved up looks down. */
	UPROPERTY(Config)
	bool bInvertMouseY = false;
};

/**
 * The player's keys. One Enhanced Input action for each EBSKey, all of them in one mapping context made from the
 * player's keys (UBSKeyUserSettings, else the defaults below); each local player controller is given the context
 * (ApplyTo), and each system binds the actions it answers to (Bind) or reads whether one is held (IsDown). A key the
 * player changes changes the context, and so the action everywhere at once. The keys never reach the server.
 *
 * What stays fixed (FixedKeys): Escape, the mouse's buttons and wheel (the camera, the clicks in the world), the
 * glider (the Jump key in the air), Shift with the target key, and Alt+Z of the photo mode. The developers' keys
 * (the F1 panel, the cheats) are not players' keys and are not here.
 */
UCLASS()
class BROKENSKY_API UBSKeyMap : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UBSKeyMap* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ------------------------------------------------------------------ the table

	static const TArray<FBSKeyInfo>& Infos();
	static const FBSKeyInfo& Info(EBSKey Key);
	static const TArray<FBSFixedKey>& FixedKeys();
	/** A heading's words. */
	static const TCHAR* GroupLabel(EBSKeyGroup Group);
	/** The action's id ("Bag"), or Count for none. */
	static EBSKey FromId(const FString& Id);
	/** The action bar's place 0..11 as a key. */
	static EBSKey SlotKey(int32 Index) { return static_cast<EBSKey>(static_cast<int32>(EBSKey::Slot1) + FMath::Clamp(Index, 0, 11)); }

	// ------------------------------------------------------------------ the keys now

	const UInputAction* GetAction(EBSKey Key) const;
	/** The key in a place (0 the first, 1 the second); an invalid key for none. */
	FKey KeyOf(EBSKey Key, int32 Place = 0) const;
	/** The first key of an action that has one, in English (the painter looks it up); bShort for an icon's corner. "" for none. */
	FString KeyName(EBSKey Key, bool bShort = false) const;
	/** A key's name in English ("Space", "Num Lock", "F"); bShort for an icon's corner ("Shift", "Num"). The painter looks it up. */
	static FString NameOfKey(const FKey& Key, bool bShort = false);
	/**
	 * An action's key as an argument of a line that names it: BSFMT("{Key} opens it.", UBSKeyMap::Arg(this, TEXT("Key"),
	 * EBSKey::Bag)). The key's name is looked up in the player's language; "no key" when the player emptied it.
	 */
	static FBSArg Arg(const UObject* WorldContext, const TCHAR* Name, EBSKey Key, bool bShort = false);
	/** A line from a setting (a loading tip) in the player's language, with each {Id} of an action ("{Bag}") put in as its key. */
	static FString FillKeys(const UObject* WorldContext, const FString& Pattern);
	/** Counts every change of a key, so that a cache can tell it is old. */
	int32 GetSerial() const { return Serial; }

	/** Whether the action is held now (its Enhanced Input value), on that controller. */
	bool IsDown(const APlayerController* Controller, EBSKey Key) const;
	/** The same, from any object of the world: false with no key map. */
	static bool IsKeyDown(const APlayerController* Controller, EBSKey Key);
	/** The action's value stayed "on" although the engine ended it or none of its keys is down (IsDown says no to it). */
	bool IsLeftOn(const APlayerController* Controller, EBSKey Key) const;
	/** A key and what it does, for the log: "D (TurnRight)"; "D" for a key with no action. */
	FString KeyForLog(const FKey& Key) const;

	/** Binds what an action does on that input component (it must be an enhanced one; a plain one is reported). */
	template <class UserClass>
	static void Bind(const UObject* WorldContext, UInputComponent* Component, EBSKey Key, ETriggerEvent Event, UserClass* Object, void (UserClass::*Func)())
	{
		UEnhancedInputComponent* Enhanced = AsEnhanced(Component);
		const UBSKeyMap* Map = Get(WorldContext);
		const UInputAction* Action = Map ? Map->GetAction(Key) : nullptr;
		if (Enhanced && Action)
		{
			Enhanced->BindAction(Action, Event, Object, Func);
		}
	}
	template <typename FunctorType>
	static void BindLambda(const UObject* WorldContext, UInputComponent* Component, EBSKey Key, ETriggerEvent Event, FunctorType&& Functor)
	{
		UEnhancedInputComponent* Enhanced = AsEnhanced(Component);
		const UBSKeyMap* Map = Get(WorldContext);
		const UInputAction* Action = Map ? Map->GetAction(Key) : nullptr;
		if (Enhanced && Action)
		{
			Enhanced->BindActionValueLambda(Action, Event, [Functor = Forward<FunctorType>(Functor)](const FInputActionValue&) { Functor(); });
		}
	}
	static UEnhancedInputComponent* AsEnhanced(UInputComponent* Component);

	/** Gives a local player controller the context of the player's keys (again after a change: it is the same object). */
	void ApplyTo(APlayerController* Controller);

	// ------------------------------------------------------------------ changing them

	/**
	 * Puts a key in a place. Refused, with OutWhy, when another action has it (nothing changes) or the game keeps it
	 * (Escape, the mouse's buttons and wheel, a gamepad's keys, the developers' panel). The action's own other key
	 * changes places with it. Saved at once.
	 */
	EBSKeyChange SetKey(EBSKey Key, int32 Place, const FKey& NewKey, FString& OutWhy);
	/** Empties a place (a right click on its button). Saved at once. */
	void ClearKey(EBSKey Key, int32 Place);
	/** Every key as the game ships them. Saved at once. */
	void ResetAll();
	/** Whether every key is as the game ships it. */
	bool IsAllDefault() const;
	/** Which action has this key; Count for none. Ignoring one place (the place being changed). */
	EBSKey WhoHas(const FKey& Key, EBSKey IgnoreKey = EBSKey::Count, int32 IgnorePlace = INDEX_NONE) const;
	/** Why the game keeps a key for itself, in English; empty when a player may use it. */
	static FString ReservedWhy(const FKey& Key);

	/** "Press any key": the next key or mouse button pressed goes to this place (Escape cancels). */
	void BeginCapture(EBSKey Key, int32 Place);
	void CancelCapture();
	/** Slate's application activation: losing it ends a wait for a key. */
	void HandleAppActive(bool bActive);
	bool IsCapturing() const { return CaptureKey != EBSKey::Count; }
	EBSKey GetCaptureKey() const { return CaptureKey; }
	int32 GetCapturePlace() const { return CapturePlace; }
	/** A key pressed while capturing (the input preprocessor, or a test). True when it was taken in (and so swallowed). */
	bool OfferCapturedKey(const FKey& Key);

	/** The last line about a change (a refusal names the action that has the key), and when it was said (FPlatformTime::Seconds). */
	const FString& GetMessage() const { return Message; }
	double GetMessageTime() const { return MessageTime; }
	bool IsMessageRefusal() const { return bMessageRefusal; }
	/** The action and place that hold the key a refusal named (Count when the last line named none): the tab marks that button. */
	EBSKey GetRefusedHolder() const { return RefusedHolder; }
	int32 GetRefusedPlace() const { return RefusedPlace; }

	// ------------------------------------------------------------------ the mouse

	static float GetMouseSpeed();
	static void SetMouseSpeed(float Speed);
	static bool IsMouseYInverted();
	static void SetMouseYInverted(bool bInverted);

	/** Every action and its keys to the log, in English (ids and the keys' own names). */
	void LogKeys(const TCHAR* Why) const;
	/** The Controls tab's words in the game's language, to Saved/Loc/<FileName>: how a language's words are checked. The file's path. */
	FString WriteTextList(const FString& FileName) const;

private:
	void LoadKeys();
	void SaveKeys() const;
	void RebuildContext();
	void Say(const FString& Words, bool bRefusal);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> Actions;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Context;

	/** Two places for each action. */
	TArray<FKey> Keys;

	TArray<TWeakObjectPtr<APlayerController>> Applied;

	TSharedPtr<FBSKeyCapture> Capture;
	FDelegateHandle AppActiveHandle;
	EBSKey CaptureKey = EBSKey::Count;
	int32 CapturePlace = 0;

	FString Message;
	double MessageTime = -1000.0;
	bool bMessageRefusal = false;
	EBSKey RefusedHolder = EBSKey::Count;
	int32 RefusedPlace = 0;
	int32 Serial = 0;
};
