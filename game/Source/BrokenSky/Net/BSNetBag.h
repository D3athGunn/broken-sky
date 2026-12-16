#pragma once

#include "CoreMinimal.h"
#include "BSItemTypes.h"

class APawn;

/**
 * The bag, trade and lessons online (stage 3, part 2; task online-003).
 *
 * On a client joined to a server, what the player's own bag is asked to do (a drag, a use, putting on, taking off,
 * throwing away: UBSInventoryComponent) and what he asks of a trader or a trainer (UBSItemSubsystem) goes to the
 * server as a numbered request, and his window shows the bag the server sends back (UBSNetBagComponent). Requests:
 *
 *     bag.move      number, from slot, to slot; what the window showed in each
 *     bag.use       number, slot; what the window showed in it
 *     bag.equip     number, slot; what the window showed in it
 *     bag.unequip   number, place (EBSEquipSlot), to slot (-1: the first empty one); what the window showed worn there
 *     bag.drop      number, slot, count; what the window showed in it
 *     trade.buy     number, count; the person, the item
 *     trade.sell    number, slot, count (-1: the whole stack); the person, what the window showed in the slot
 *     trainer.learn number; the person, the skill (none: everything he can teach now)
 *
 * The server checks each as if a cheater had sent it: a number above the last it dealt with and at most
 * UBSNetBagComponent::AskAhead above it, slots and places that exist and still hold what his window showed there
 * (if not, a change of the server's came first, and nothing is done: Changed), a hero who is alive for a trade or a lesson and stands within UBSNetSettings::PersonReach of a place where the
 * person stands (the people's places are worked out on the server too; nobody's body is there), and then the rules of
 * single player for his own bag and unit (the item is sold there, the purse holds enough, the class and level allow
 * the skill). A refusal goes back to his window with its reason.
 */
struct BROKENSKY_API FBSNetBag
{
	/** Once for the whole process: the requests' handlers on the server, the client's route for the bag's asks. */
	static void RegisterOnce();

	/** A refusal, counted where it happens for the tests ("bag.refused_<reason>"). */
	static void CountRefusal(FName Kind, EBSItemResult Result);

	/** The result's own word (TooFar, TooPoor). */
	static FString ResultWord(EBSItemResult Result);

	/** May this hero deal with the person now: alive, and within reach of a place where they stand. Done, Dead,
	 *  TooFar, or NotThere (the result given) when there is no such person in this level. */
	static EBSItemResult CheckPerson(const APawn* Hero, FName NpcId, EBSItemResult NotThere);
};
