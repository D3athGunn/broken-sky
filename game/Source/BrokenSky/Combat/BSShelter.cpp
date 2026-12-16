#include "BSShelter.h"
#include "BSCombatComponent.h"
#include "BSLoadingSubsystem.h"
#include "BSNet.h"
#include "BSUISubsystem.h"

bool FBSShelter::IsUp(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return false;
	}
	// A dedicated server shows nothing to anyone: no loading screen or title of its own hides its world. (A player's
	// screen online is his client's; the server does not hear of it yet.)
	if (FBSNet::IsDedicatedServer(WorldContext->GetWorld()))
	{
		return false;
	}
	if (UBSLoadingSubsystem::IsCovering(WorldContext))
	{
		return true;
	}
	const UBSUISubsystem* UI = UBSUISubsystem::Get(WorldContext);
	return UI && UI->GetModel().bTitle;
}

bool FBSShelter::Shelters(const UBSCombatComponent* Unit)
{
	return Unit && Unit->IsPlayer() && IsUp(Unit);
}
