#pragma once

#include "CoreMinimal.h"

class APawn;
class UBSNetPlayerComponent;
class UWorld;
struct FBSNetArgs;

/**
 * The cheater's client, and the server's eye on it (online, piece X, 13 Dec 2026). Tests only: both work only in a game
 * started for tests (-BSNetTests), and a shipping build has none of it.
 *
 * On the client (its script, Tools/Tests/online_cheater_a.txt):
 *
 *   BSNetCheater kinds <passes> <a second> <seed>    every kind of request the game knows (FBSNetRequests::Handle), so many
 *                                               times each, with nothing in it, with numbers out of every range, with the
 *                                               design's own names in the wrong places and with units that are not his.
 *                                               The same seed sends the same.
 *   BSNetCheater calls <passes> <a second> <seed>    every call a client can make on his own controller, his hero and their
 *                                               parts, the engine's own among them, found in the classes themselves: a call
 *                                               nobody thought of is sent too. (Not the moves, which online_cheats has, nor
 *                                               the tests' own words.)
 *   BSNetCheater call <function> [value ...]     one such call by its name, its values in the engine's own writing.
 *   BSNetCheater burst <function> <times>        that call so many times in one frame.
 *
 * On the server (a word of the client's script):
 *
 *   BSNetAudit start                             from now on each request and each call is watched while the server deals
 *                                               with it: did its log say why it was refused, and does any player's hero have
 *                                               more than before it (silver, things, level, lessons, quests, blessings, ...)?
 *   BSNetAudit check <tag> [key=value ...]       writes a line for each kind and checks the counts: gained (a hero had more
 *                                               after one), other (another player's hero was changed by one), silent (one
 *                                               changed nothing and no line said why), missing (kinds never heard), and what
 *                                               the whole time did: richer (a hero who has more than at the start), named,
 *                                               bodied, paused (frames the world stood still), slowed, marked (a console
 *                                               word of a client's ran here), view_far (metres), lines (written to the log).
 *                                               _over and _under as in BSNetRequests.
 */
struct FBSNetAudit
{
	/** One request or call of a player's while the server deals with it. Does nothing unless an audit runs. */
	struct BROKENSKY_API FScope
	{
		FScope(const AActor* Hero, FName What, const FBSNetArgs* Args = nullptr);
		~FScope();
		FScope(const FScope&) = delete;
		FScope& operator=(const FScope&) = delete;

	private:
#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD
		struct FState;
		TUniquePtr<FState> State;
#endif
	};

	/** The server: the test word "audit" (UBSNetPlayerComponent::ServerTest). */
	static void Word(UWorld* World, UBSNetPlayerComponent* Asker, const FString& Args);

	/** The server: nothing is watched any more (its world ends). */
	static void End();
};
