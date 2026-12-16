// The secret demon's windows (demon-001): the interface follows the demon's subsystem, the way it follows the quests'.

#include "BSUISubsystem.h"
#include "BSDemonSubsystem.h"
#include "BSUISettings.h"
#include "BrokenSky.h"

void UBSUISubsystem::UpdateDemon()
{
	const UBSDemonSubsystem* Demon = Model.bTitle ? nullptr : UBSDemonSubsystem::Get(this);
	const bool bOpen = Demon && (Demon->IsRiddleOpen() || Demon->IsChoiceOpen());
	const bool bChoice = Demon && Demon->IsChoiceOpen();
	// The question marks give way to the choice at once (a window of its own: it opens anew).
	if (bOpen != Model.bDemonOpen || bChoice != bDemonChoiceShown)
	{
		const bool bWasOpen = Model.bDemonOpen;
		Model.bDemonOpen = bOpen;
		Model.DemonChanged = Model.Now;
		bDemonChoiceShown = bChoice;
		if (bOpen != bWasOpen || bOpen)
		{
			PlaySound(bOpen ? TEXT("window_open") : TEXT("window_close"));
		}
		if (UBSUISettings::Get()->bDebugLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: the demon's window %s"), !bOpen ? TEXT("closes") : bChoice ? TEXT("of the choice opens") : TEXT("of question marks opens"));
		}
		UpdateEscapeKey();
	}
}
