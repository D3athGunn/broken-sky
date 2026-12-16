#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSServiceCheats.generated.h"

class UBSUISubsystem;

/**
 * The test commands of the services' markers (task items-001, point 5; UI/BSUIServices.cpp), on the console and in
 * test scripts (Tools/Tests/items_services_*.txt). An extension of the cheat manager: there in development builds,
 * gone in shipping. Results go to LogBrokenSky; a check that fails is an Error. Pass every parameter in a test script.
 * A person is named as on the name plates, spaces as underscores (Hobrek_Twice-Fed).
 */
UCLASS()
class BROKENSKY_API UBSServiceCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/**
	 * One row per person of the design (all of them, also those with no body now) to Saved/Rounds/npc_markers.md: id,
	 * name, title, where, the quest's marker now, the service, what shows over the head and on the minimap, the service's
	 * line, and the rule of before; and a count line to the log.
	 */
	UFUNCTION(Exec)
	void BSServiceList();

	/**
	 * A check that answers yes, or is an Error with what it is (values: spaces as underscores):
	 *   head.<Name> <piece>    the marker over the head (marker_service_trader, marker_quest_available, none; noplate: no plate now)
	 *   glyph.<Name> <piece>   the service's glyph at the start of the line under the name (none)
	 *   line.<Name> <words>    the service's line under the title (none)
	 *   mini.<Name> <piece>    the person's mark on the minimap and the map (none)
	 *   tip.<Name> <words>     the map's tooltip of that mark under its title: its lines joined by / (none)
	 *   shown.<Name> <words>   the tooltip the HUD draws now: that person's, its lines joined by / (none; another's:<title>)
	 */
	UFUNCTION(Exec)
	void BSServiceExpect(const FString& What, const FString& Value);

	/** On the open map, the pointer goes onto the person's mark, so that its tooltip shows (BSUIHover map ...); the tooltip's lines go to the log. */
	UFUNCTION(Exec)
	void BSServiceMapHover(const FString& Name);

private:
	UBSUISubsystem* GetSubsystem() const;
};
