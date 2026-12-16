#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BSUIOnlineEnd.generated.h"

class SBSOnlineEnd;
class UNetDriver;

/** Why a connection to a server ended, or never began (online's piece P, 12 Dec 2026). One plain message for each. */
enum class EBSOnlineEnd : uint8
{
	None,
	Lost,          // the server fell silent, or the way to it did
	Closed,        // the server ended while he played
	Full,          // no room for another player
	OtherVersion,  // the server is another build
	NotLetIn,      // the server refused his hero, for any other reason
	NoAnswer       // nothing answers at that address
};

/**
 * The end of a connection. A joined client whose server stops, or who is refused at the door, is taken by the engine to
 * the game's own level. Until 12 Dec 2026 that happened without a word. Now this listens to the engine's network and
 * travel failure events, keeps the first reason, and shows it in a small window once the level is there.
 *
 * It also guards the single-player save. A player joins with -BSNoTitle, so he used to fall straight into the
 * single-player world, as the game's default hero, and a minute later the save was written over his own hero. Now the
 * save stands still from the moment he is in a server's world (UBSSaveSubsystem::SetInWorld), however he leaves it, and
 * a player always comes back to the title, where Continue gives him his hero as he left him.
 *
 * Single player and a dedicated server never see any of it. No part of Net/ is changed: a server that wants to say why
 * it refuses a hero answers PreLogin with one of the words ReasonOf knows (kWord... in the .cpp).
 */
UCLASS()
class BROKENSKY_API UBSOnlineEndSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UBSOnlineEndSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** What the engine's event means to a player. bReached: the server had answered and its world was being loaded or
	 *  there; bPlayed: he had his hero in it. */
	static EBSOnlineEnd ReasonOf(ENetworkFailure::Type Type, const FString& Words, bool bReached, bool bPlayed);
	static EBSOnlineEnd ReasonOf(ETravelFailure::Type Type);

	/** The window's title and its sentence, in English: the painter looks them up. */
	static const TCHAR* TitleOf(EBSOnlineEnd Reason);
	static const TCHAR* WordsOf(EBSOnlineEnd Reason);
	/** For the log and the tests: lost, closed, full, version, refused, silent, none. */
	static const TCHAR* IdOf(EBSOnlineEnd Reason);

	/** The last end since the game started (kept after the window is closed). */
	EBSOnlineEnd GetLast() const { return Last; }
	bool IsShown() const { return Window.IsValid(); }
	/** He has (or had, until the connection ended) his hero in a server's world. */
	bool HasPlayed() const { return bOnline && bPlayed; }

	/** Put a message up now, with no connection behind it (a test's pictures). */
	void ShowForTest(EBSOnlineEnd Reason);
	void CloseWindow();

private:
	void WhenNetworkFails(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Words);
	void WhenTravelFails(UWorld* World, ETravelFailure::Type Type, const FString& Words);
	void WhenLevelLoaded(UWorld* World);
	void Note(EBSOnlineEnd Reason, const FString& From);
	/** Nothing is written into the player's slot until he has chosen his hero at the title. */
	void HoldSave();
	void StartTicking();
	/** Is this failure this game's own connection to a server? Never another game instance's. */
	bool IsOurs(const UWorld* World, const UNetDriver* Driver) const;
	bool Tick(float DeltaSeconds);
	void Show(EBSOnlineEnd Reason);

	/** The first reason since the last window; None when there is nothing to say. */
	EBSOnlineEnd Pending = EBSOnlineEnd::None;
	EBSOnlineEnd Last = EBSOnlineEnd::None;
	/** This game is in a server's world (from its level's load until the game's own level is there again). */
	bool bOnline = false;
	bool bPlayed = false;
	/** He came back from a server's world: the title is due, with a message or without one. */
	bool bBack = false;
	/** Seconds the level he fell back to has had its hero. */
	float HeroSeconds = 0.f;
	bool bScriptStarted = false;

	TSharedPtr<SBSOnlineEnd> Window;
	TSharedPtr<class IInputProcessor> Keys;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle LoadedHandle;
};
