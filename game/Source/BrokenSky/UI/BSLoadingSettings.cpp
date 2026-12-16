#include "BSLoadingSettings.h"

#include "BSText.h"

UBSLoadingSettings::UBSLoadingSettings()
{
	// Tips: each was checked against the game's own keys and rules on 21 Nov 2026 (the keys in BSUISubsystem.cpp and
	// BSPlayerController.cpp, the trainer's levels in npcs.json, the revive's share in BSCombatSettings.h).
	Tips = {
		// The player's own keys are put in where an action's id stands in braces (UBSKeyMap::FillKeys, controls-001).
		BSLOC("{Bag} opens your bag, {Map} the map, {Character} your character and {QuestLog} the quest log."),
		BSLOC("{Mount} calls your mount and sends it off again."),
		BSLOC("{AutoRun} keeps your hero walking. A step of your own stops it."),
		BSLOC("In the air, {MoveForward} dives and {MoveBack} slows the wing. {Jump} folds it."),
		BSLOC("Hold a mouse button and move the mouse to look about. The wheel brings the camera near or far."),
		BSLOC("{Chat} opens the chat. A line that begins with a slash is a command: /wave waves at your target."),
		BSLOC("Your class trainer teaches a new skill at level 2 and another at level 4. Look for the anvil on the map."),
		BSLOC("Type /invite and a name: anyone in the world may join your group."),
		BSLOC("Escape closes the window on top. With none open it brings the menu."),
		BSLOC("{Interact} talks to the person, or uses the thing, named at the foot of the screen."),
		BSLOC("A fallen hero stands again at the nearest safe place, with half his health."),
		BSLOC("Out of a fight a hero mends by himself. Stand a moment before the next one.")
	};
}
