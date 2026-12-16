#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

/**
 * One answer to "who runs the rules here" (online, stage 1; the wiki page tech-online).
 *
 * The game was written for one player on one machine. Online it runs in three places: a dedicated server that has
 * no screen, and each player's client joined to it. Every system that must behave differently in one of them asks
 * here, so the rule is written once:
 *
 *   single player (no network at all)   everything as it always was: every question below answers as before
 *   a dedicated server                  the shared world's rules; no pictures, no sound, no local player
 *   a client joined to a server         pictures, sound and the player's keys; it asks the server and shows its answer
 *
 * Stage 3 (task online-003) moves the world's rules to the server one system at a time. A system that is the
 * server's already asks RunsWorldRules (creatures and combat first); one that still serves a single player on one
 * machine asks RunsLocalPlayerRules and stands still online until its turn (AI players, people, quests, the save).
 * How a feature is written for both: knowledge/online-and-servers.md, "How to write a game feature that works online".
 *
 * Header only but for ShareIdentity (BSNet.cpp), with nothing of the game in it, so any system can include it without
 * knowing the network code.
 */
struct FBSNet
{
	/** No network at all: the single-player game. Also true where there is no world to ask. */
	static bool IsSinglePlayer(const UWorld* World)
	{
		return !World || World->GetNetMode() == NM_Standalone;
	}

	/** A dedicated server's world. */
	static bool IsDedicatedServer(const UWorld* World)
	{
		return World && World->GetNetMode() == NM_DedicatedServer;
	}

	/** The world of a client that has joined a server. */
	static bool IsJoinedClient(const UWorld* World)
	{
		return World && World->GetNetMode() == NM_Client;
	}

	/** Do the shared world's rules run in this world: single player and a dedicated server, never a joined client. */
	static bool RunsWorldRules(const UWorld* World)
	{
		return IsSinglePlayer(World) || IsDedicatedServer(World);
	}

	/** A system that still serves one player on one machine (not online yet): single player only. */
	static bool RunsLocalPlayerRules(const UWorld* World)
	{
		return IsSinglePlayer(World);
	}

	/** Does a player sit at this machine (keys, the interface, the camera): single player and a joined client. */
	static bool HasLocalPlayer(const UWorld* World)
	{
		return !IsDedicatedServer(World);
	}

	/** Does anyone look at this world (pictures, sound, effects)? Not on a dedicated server. */
	static bool ShowsWorld(const UWorld* World)
	{
		return !IsDedicatedServer(World);
	}

	/**
	 * Is this pawn moved from another machine? True for another player's hero on a client (it comes from the server),
	 * and on the server for the hero of a player on another machine (it comes from that player's client). False in
	 * single player, for the hero a player steers on his own machine, and for anything the server moves itself.
	 * A pawn that is net-driven takes its place, its facing and its ways of moving (mount, glide, swim) from the
	 * network and works none of them out itself.
	 */
	static bool IsNetDriven(const APawn* Pawn)
	{
		if (!Pawn)
		{
			return false;
		}
		const ENetRole Local = Pawn->GetLocalRole();
		if (Local == ROLE_SimulatedProxy)
		{
			return true;
		}
		return Local == ROLE_Authority && Pawn->GetRemoteRole() == ROLE_AutonomousProxy && !Pawn->IsLocallyControlled();
	}

	/** The server's own copy of a hero that a player on another machine moves. */
	static bool IsServerCopyOfRemote(const APawn* Pawn)
	{
		return Pawn && Pawn->GetLocalRole() == ROLE_Authority && Pawn->GetRemoteRole() == ROLE_AutonomousProxy && !Pawn->IsLocallyControlled();
	}

	/** Another player's hero as a client sees it. */
	static bool IsOthersHeroOnClient(const APawn* Pawn)
	{
		return Pawn && Pawn->GetLocalRole() == ROLE_SimulatedProxy;
	}

	/** A hero a player steers on this machine while joined to a server. */
	static bool IsOwnHeroOnClient(const APawn* Pawn)
	{
		return Pawn && Pawn->GetLocalRole() == ROLE_AutonomousProxy;
	}

	/**
	 * An actor a client joined to a server made for itself and the server never sent: a person's body (the people are
	 * each window's own, stage 3, part 3), which is a hero's kind of body. A joined client has authority over nothing
	 * the server sends, so this is never a player's hero. A hero's network parts on such an actor do nothing.
	 */
	static bool IsClientsOwnActor(const AActor* Actor)
	{
		return Actor && IsJoinedClient(Actor->GetWorld()) && Actor->GetLocalRole() == ROLE_Authority;
	}

	/**
	 * On a server: every machine is sent the hero's identity as his body has it now (his name plate's guild, his level),
	 * through his player's state. Nothing on a client or in single player. (BSNet.cpp; online-a-001, lane online's
	 * function of 8 Dec 2026, so that a rule never reaches the player's state itself.)
	 */
	static void ShareIdentity(APawn* Hero);
};
