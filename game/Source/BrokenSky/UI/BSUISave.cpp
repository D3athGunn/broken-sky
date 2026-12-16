// The interface's side of saving: the title's Continue (the interface's own section is BSUIHelp.cpp's), the asking
// before a saved hero is replaced, and the state report. The frame is UBSSaveSubsystem (Source/BrokenSky/Save).

#include "BSUISubsystem.h"
#include "BSHeroCharacter.h"
#include "BSLoadingSubsystem.h"
#include "BSSaveSubsystem.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "BSText.h"

namespace
{
	FString PlayedWords(double Seconds)
	{
		const int32 Minutes = FMath::FloorToInt32(Seconds / 60.0);
		if (Minutes < 1)
		{
			return BSLOC("under a minute played");
		}
		return Minutes < 60 ? BSFMT("{Minutes} min played", { TEXT("Minutes"), Minutes })
			: BSFMT("{Hours} h {Minutes} min played", { TEXT("Hours"), Minutes / 60 }, { TEXT("Minutes"), Minutes % 60 });
	}
}

void UBSUISubsystem::UpdateSave()
{
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		// The place for the file's summary: the named place he is in, else the region.
		if (!Model.bTitle)
		{
			Save->NotePlace(Model.PlaceName.IsEmpty() ? Model.RegionName : Model.PlaceName);
		}
	}
}

// ---------------------------------------------------------------------------------------------- the title

void UBSUISubsystem::GetSavedHeroWords(bool& bOutCanContinue, FString& OutButton, FString& OutLine, FString& OutSecondLine) const
{
	bOutCanContinue = false;
	OutButton = BSLOC("Continue");
	OutLine.Reset();
	OutSecondLine.Reset();
	UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this);
	if (!Save || !Save->HasSlot())
	{
		OutLine = BSLOC("This run of the game keeps no save.");
		return;
	}
	const FBSSaveSummary& Saved = Save->GetSummary();
	if (Saved.bReadable)
	{
		bOutCanContinue = true;
		OutButton = BSFMT("Continue as {Name}", FBSArg::Typed(TEXT("Name"), Saved.Name));
		const FString ClassName = ClassDisplayName(Saved.ClassId);
		OutLine = Saved.Place.IsEmpty() ? BSFMT("Level {Level} {Class}", { TEXT("Level"), Saved.Level }, { TEXT("Class"), ClassName })
			: BSFMT("Level {Level} {Class} · {Place}", { TEXT("Level"), Saved.Level }, { TEXT("Class"), ClassName }, { TEXT("Place"), Saved.Place });
		OutSecondLine = PlayedWords(Saved.SecondsPlayed);
	}
	else if (Saved.bExists)
	{
		OutLine = BSLOC("The saved hero could not be read:");
		OutSecondLine = BSFMT("{Problem}. New hero starts afresh.", { TEXT("Problem"), Saved.Problem });
	}
	else
	{
		OutLine = BSLOC("No saved hero yet.");
	}
}

bool UBSUISubsystem::ContinueHero()
{
	// The loading screen comes first and calls this again when it is whole (then, and in a run without it, it answers no).
	const TWeakObjectPtr<UBSUISubsystem> Weak(this);
	if (UBSLoadingSubsystem::CoverThen(this, TEXT("Continue"), [Weak]() { if (UBSUISubsystem* Self = Weak.Get()) { Self->ContinueHero(); } }))
	{
		return true;
	}
	UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this);
	if (!Save || !Save->Continue())
	{
		ShowError(BSLOC("There is no saved hero to continue"));
		return false;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the saved hero continues from the title"));
	ShowTitle(false);
	PlaySound(TEXT("enter_world"));
	return true;
}

bool UBSUISubsystem::IsReplaceAsked() const
{
	return Model.Now - ReplaceAskedAt < 4.0;
}

bool UBSUISubsystem::TryEnterWorld()
{
	if (Model.Account.Active())
	{
		AccountAction(EBSAccountAction::Submit);
		return false; // Only the asynchronous ticket reply may start travel.
	}
	UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this);
	// Beside a saved hero the first press only asks.
	if (Save && Save->HasSlot() && Save->GetSummary().bReadable && !IsReplaceAsked() && IsValidHeroName(Model.TitleChoice.Name.TrimStartAndEnd()))
	{
		ReplaceAskedAt = Model.Now;
		PlaySound(TEXT("click"));
		return false;
	}
	ReplaceAskedAt = -1000.0;
	// A hero who can be made steps in behind the loading screen (as Continue does, above).
	const TWeakObjectPtr<UBSUISubsystem> Weak(this);
	if (IsValidHeroName(Model.TitleChoice.Name.TrimStartAndEnd())
		&& UBSLoadingSubsystem::CoverThen(this, TEXT("Enter the World"), [Weak]() { if (UBSUISubsystem* Self = Weak.Get()) { Self->EnterWorld(Self->Model.TitleChoice); } }))
	{
		return true;
	}
	return EnterWorld(Model.TitleChoice);
}

void UBSUISubsystem::LogSaveState() const
{
	UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this);
	if (!Save)
	{
		return;
	}
	bool bCanContinue = false;
	FString Button, Line, Second;
	GetSavedHeroWords(bCanContinue, Button, Line, Second);
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: save: slot %s; in the world %d; %.0f s played; the title's Continue %s: '%s' / '%s' / '%s'"),
		Save->HasSlot() ? *Save->GetSlot() : TEXT("none"), Save->IsInWorld() ? 1 : 0, Save->GetSecondsPlayed(), bCanContinue ? TEXT("lit") : TEXT("grey"), *Button, *Line, *Second);
}
