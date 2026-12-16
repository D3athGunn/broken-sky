#include "BSTextSubsystem.h"

#include "BSText.h"
#include "BrokenSky.h"
#include "UObject/UObjectIterator.h"

void UBSTextSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FBSText::Startup();
	UBSTextCheats::RegisterWithCheatManagers();
}

void UBSTextCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSTextCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSTextCheats>(Manager));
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

void UBSTextCheats::BSLanguage(const FString& Culture)
{
	if (Culture == TEXT("next"))
	{
		FBSText::NextLanguage();
	}
	else if (!Culture.IsEmpty())
	{
		// A language the game does not ship is refused: it must not quietly become the first one and be remembered.
		if (!FBSText::Languages().Contains(Culture))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLanguage: NO, the game ships no language '%s'"), *Culture);
			return;
		}
		FBSText::SetLanguage(Culture);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSLanguage: %s (%d shipped)"), *FBSText::GetLanguage(), FBSText::Languages().Num());
}

void UBSTextCheats::BSLanguageExpect(const FString& Culture)
{
	if (FBSText::GetLanguage() == Culture)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanguageExpect: ok, the language is %s"), *Culture);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLanguageExpect: NO, the language is %s, not %s"), *FBSText::GetLanguage(), *Culture);
	}
}

void UBSTextCheats::BSTextLookup(const FString& Words, int32 Differs)
{
	const FString Source = Words.Replace(TEXT("_"), TEXT(" "));
	const FString Found = FBSText::Tr(Source);
	const bool bDiffers = !Found.Equals(Source, ESearchCase::CaseSensitive);
	if (Differs < 0 || bDiffers == (Differs != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTextLookup: %s'%s' (%s) is '%s' in %s"), Differs < 0 ? TEXT("") : TEXT("ok, "), *Source, *FBSText::KeyOf(Source), *Found, *FBSText::GetLanguage());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTextLookup: NO, '%s' (%s) is '%s' in %s"), *Source, *FBSText::KeyOf(Source), *Found, *FBSText::GetLanguage());
	}
}
