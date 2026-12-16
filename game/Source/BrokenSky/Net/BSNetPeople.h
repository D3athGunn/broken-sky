#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * The people online (stage 3, part 3, third piece; task online-003).
 *
 * The server knows where every person of the zone stands, with no body: it checks a trade or a lesson by that place
 * (FBSNetBag::CheckPerson). Each client joined to it shows the people as single player does, from the same data: the
 * bodies near its own hero, their turning to him, their lines and his talk with them are that window's own, and what a
 * person does for him is asked of the server. The riders of a patrol stand at their posts online (UBSNpcSubsystem::Tick).
 *
 * A test's look at them (development builds only: a shipping build has no such word):
 *
 *   BSNetPeople <tag> [key=value ...]       the server and every client write one line of the people as that machine
 *                                           has them, under the same tag, and check the pairs
 *   BSNetPeopleHere <tag> [key=value ...]   this machine's line only (the server asks each client for it with this word;
 *                                           a client's script uses it for what only its own window has)
 *
 * The line's words:
 *       people      how many of the design's people (each body of a role with several) this machine has;
 *       design      how many the design gives (each person's count): always checked, people=design;
 *       unknown     how many of them name no person of the design (always checked: 0);
 *       twice       how many stand twice under the same id and copy (always checked: 0);
 *       wrong_count how many persons of the design this machine has more or fewer of than the design gives, and copies
 *                   numbered beyond it (always checked: 0; the sum alone could hide a missing one and an extra one);
 *       places      a fingerprint of each one's id, which of several, place across the ground to the whole decimetre
 *                   and floor (the layout's height, where it names one), in one order: the same on every machine where
 *                   everyone stands at the same place;
 *       away        how many stand off the post the start gave them (more than 1 cm: a rider on his patrol);
 *       riders      how many of them ride a patrol now;
 *       bodies      how many have a body here (a server makes none: always checked there, 0);
 *     and on a client only (na on a server):
 *       noground    how many have no ground under their place here, and so no body;
 *       noground_near  how many of those stand within the body radius of this client's own hero (they are not missing:
 *                   a test holds them to 0 where it stands);
 *       bodies_off  how many bodies stand more than 50 cm across from their person's place, or with their feet more than
 *                   30 cm above or below the ground found there;
 *       floorless   how many bodies have no ground under their feet now (a fresh look down, 50 cm over to 100 cm under);
 *       near        how many bodies stand within the body radius of this client's own hero (UBSNpcSettings::BodyRadius);
 *       missing     how many people within that radius have no body (none with no ground);
 *       far         how many bodies stand beyond the radius at which a body goes (BodyRadius times BodyRadiusSlack);
 *       body:<id>   (a pair only) how many bodies of that person stand at their place here: body:npc_ossenka=1.
 *
 * A pair is key=value (the word itself), or key_over=n, key_under=n (a whole number against the line's). A pair a server
 * cannot say passes there, and says so. What a word takes is checked before anything is written or sent on (Check): a
 * tag of letters, digits and _, at most 24 pairs of known words, values of letters, digits and _, whole numbers where a
 * number is compared, and a person's id of letters, digits and _. That the design has that id is the line's own check
 * (Write): it is looked up, never added to the engine's table of names.
 *
 * Read in the logs by Tools/Online/net_see.py: one line under each tag in each machine's log, labelled with that machine
 * (a client's with the hero its own command line gives it); people, design, unknown, twice, wrong_count, places, away and
 * riders the same on all three; and one fingerprint of the places in the whole run (online nobody moves).
 */
struct BROKENSKY_API FBSNetPeople
{
	/** Is this a word the test takes (see above)? If not, why not. */
	static bool Check(const FString& TagAndExpectations, FString& OutWhy);

	/** This machine's line of the people, and its checks of the pairs. False if a pair does not hold. */
	static bool Write(const UWorld* World, const FString& TagAndExpectations);

	/** The server, at a client's word or its own: its own line now, and every client asked for its own (BSNetPeopleHere).
	 *  A word that Check refuses is counted (net.people_refused) and goes nowhere. */
	static void ServerAsk(UWorld* World, const FString& TagAndExpectations);
};
