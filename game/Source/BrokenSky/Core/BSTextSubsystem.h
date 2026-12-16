#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BSTextSubsystem.generated.h"

/** Puts the remembered language on when the game starts (FBSText::Startup) and adds the language's test commands. */
UCLASS()
class BROKENSKY_API UBSTextSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
};

/**
 * The language's test commands, on the console and in test scripts. An extension of the cheat manager: there in
 * development builds, gone in shipping. Results go to LogBrokenSky; a line that begins "Error:" fails the test.
 */
UCLASS()
class BROKENSKY_API UBSTextCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** The language now; with a culture name (en, ...), change to it as the menus' Language row does. "next": the next of the list. */
	UFUNCTION(Exec)
	void BSLanguage(const FString& Culture = TEXT(""));

	/** An error line unless the language now is this one. */
	UFUNCTION(Exec)
	void BSLanguageExpect(const FString& Culture = TEXT("en"));

	/** A text looked up now (underscores for spaces), logged with its key; with Differs 1 an error line unless it differs from the English, with 0 unless it is the same. */
	UFUNCTION(Exec)
	void BSTextLookup(const FString& Words = TEXT(""), int32 Differs = -1);
};
