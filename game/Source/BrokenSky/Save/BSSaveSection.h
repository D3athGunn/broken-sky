#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * One system's part of the save (agents/reports/SAVE.md, part 2). Add it to the bases of the subsystem that
 * owns the state and register it with UBSSaveSubsystem::RegisterSection in OnWorldBeginPlay (a game instance
 * subsystem: in Initialize).
 *
 * The rules, in short: never crash on what you read (every field may be missing or wrong); reading and
 * resetting are silent (no reward twice, no chat line, no toast, no "something happened" delegate);
 * ResetSave is a real reset to what a new hero starts with; save the design's ids, never indices or pointers;
 * do not save what the hero's own section has (name, race, sex, class, level, place).
 */
class IBSSaveSection
{
public:
	virtual ~IBSSaveSection() = default;

	/** The key in the file ("combat", "quests", "mounts", "glide"). Never renamed. */
	virtual FName GetSaveName() const = 0;

	/** Yours; raise it when what you write changes its meaning. */
	virtual int32 GetSaveVersion() const = 0;

	/** Everything you want back, as JSON fields. */
	virtual void WriteSave(FJsonObject& Out) const = 0;

	/** Put it back. In was written by SavedVersion, which is never above GetSaveVersion(). */
	virtual void ReadSave(const FJsonObject& In, int32 SavedVersion) = 0;

	/** Become what a new hero starts with: called for a new hero, and at a load whose file has no section of yours (or a newer one). */
	virtual void ResetSave() = 0;
};
