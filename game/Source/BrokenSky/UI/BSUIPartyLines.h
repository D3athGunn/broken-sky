#pragma once

#include "CoreMinimal.h"

class UBSUISubsystem;
class UWorld;

/**
 * The online party in the player's chat (piece G): what the server refused and what happened, in words. The words are
 * the interface's (UI/BSUIParty.cpp, with single player's party lines); Party/BSPartySubsystem.h says by number what
 * the server told this client. Each is nothing in single player, where the AI players' party has its own lines.
 */
struct BROKENSKY_API FBSUIPartyLines
{
	/** A refusal of one of his party requests (EBSPartyRefusal's number, of the request EBSPartyAsk's), a red line.
	 *  bYours: the one it names is of his own party. Name: whom it names, or none. */
	static void ShowRefusal(UWorld* World, int32 Why, int32 Ask, bool bYours, const FString& Name);

	/** News of his party (EBSPartyNews's number), about the hero named. */
	static void ShowNews(UWorld* World, int32 What, const FString& Name);

	/** /accept or /decline on a client joined to a server, with no word or "party": the invite of a real player's party
	 *  that waits is answered (or he is told none waits). False anywhere else, or for another word (/accept guild): the
	 *  caller does as before. */
	static bool AnswerOnline(UBSUISubsystem* Interface, bool bAccept, const FString& Word);

	/** /leave on a client joined to a server: the server is asked (or he is told he is in no party). False anywhere else. */
	static bool LeaveOnline(UBSUISubsystem* Interface);
};
