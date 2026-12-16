#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class ABSPlayerState;
class ACharacter;
class APlayerController;

/** One player's hero on a realm server, as a section of his record is given him. Everything in it is there. */
struct FBSNetHeroRef
{
	APlayerController* Player = nullptr;
	ABSPlayerState* State = nullptr;
	ACharacter* Body = nullptr;
};

/**
 * One system's part of a hero's record on a realm server (online, stage 5; server/CONTRACT.md, "A hero's record"): what
 * IBSSaveSection is to the single-player save, for each player's hero. Register it with UBSNetRealm::RegisterSection when
 * the world begins to play (UBSNetRealm::Get is null where there is no accounts service: then there is nothing to do).
 *
 * The rules, in short:
 * - The server owns the record. Nothing a client says is written in it; write what the server's own parts hold.
 * - ReadHero puts everything of yours in its place, so that nothing is left of the moments he stood here before his record
 *   was read. It touches his own hero only, nothing of the world: a later section may still keep him out.
 * - Reading and starting are silent: no reward again, no chat line, no toast, no "something happened".
 * - Every field you read may be missing or wrong: never crash on it. One you can do without takes its start value; when the
 *   rest makes no hero, return false: he is sent away and his record stays as it is.
 * - Save the design's ids, never an index or a pointer.
 * - ReadHero or StartHero is called once for each visit, in the sections' order, before the first WriteHero. Until every
 *   section is read nothing of him is saved, so a half-read hero never replaces his record. A section of a newer game
 *   than this server's is never begun anew: such a hero is not let in here.
 * - Call UBSNetRealm::RequestSave after a step that must not be lost (a purchase, a reward): it is written within a second,
 *   the whole record in one step, so write both sides of such a step (the thing and the silver) before you call it.
 */
class IBSNetHeroSection
{
public:
	virtual ~IBSNetHeroSection() = default;

	/** The key in the record: small letters, digits and _, at most 32 ("combat", "quests"). Never renamed. (A packaged program may
	 *  give it back with capitals: BSNetRealm.cpp writes and reads it in small letters.) */
	virtual FName GetSectionName() const = 0;

	/** Yours; raise it when what you write changes its meaning. */
	virtual int32 GetSectionVersion() const = 0;

	/** Are his parts there to read into (his unit, his bag, his book)? Asked each frame until yes, for at most 30 s. */
	virtual bool IsReadyFor(const FBSNetHeroRef& Hero) const = 0;

	/** Everything you want back, as JSON fields, made anew each time (a record on its way is sent again as it was). False when it cannot be said whole now (a part of him is gone): then nothing
	 *  of this moment is saved, of no section, and his record stays what it was a moment before. */
	virtual bool WriteHero(const FBSNetHeroRef& Hero, FJsonObject& Out) const = 0;

	/** Put it back. In was written by SavedVersion, which is never above GetSectionVersion(). False when no hero can be made
	 *  of it. */
	virtual bool ReadHero(const FBSNetHeroRef& Hero, const FJsonObject& In, int32 SavedVersion) = 0;

	/** His first visit, or a record that has no section of yours at all: what a new hero starts with. */
	virtual void StartHero(const FBSNetHeroRef& Hero) = 0;

	/** What the list of his heroes shows beside the name, if it is yours to say: his level (the fight's section), the place he
	 *  is at (the places' section: the design's id). Both stay as the record has them until a section says otherwise. */
	virtual void WriteListed(const FBSNetHeroRef& Hero, int32& Level, FString& Place) const {}
};
