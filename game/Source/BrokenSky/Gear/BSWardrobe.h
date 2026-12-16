#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSWardrobe.generated.h"

struct FStreamableHandle;

/**
 * The bodies, mounts and weapons of a world a player has joined, in memory before anybody who has them comes into view
 * (piece MM, 14 Dec 2026). In single player the game mode loads them before play begins (ABSGameMode,
 * UBSGameSettings::LoadBodiesAndMounts). A client has no game mode, so there every hero who came into view was read from the
 * disk in that frame: 60 to 107 ms where several came together, seconds on a cold disk. Here the same list is loaded in
 * the background as the world begins, with the bare parts of the heroes' bodies, and held while the world stands. The
 * loading screen waits for it, at most HoldScreenSeconds more than it would stand without it.
 * What a hero wears is loaded as he comes (UBSWornComponent::LoadAhead). A client that draws nothing asks for nothing.
 */
UCLASS()
class BROKENSKY_API UBSWardrobe : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The meshes and classes the settings name for bodies, mounts and weapons, with the weapons' effects. */
	static void BodiesAndMounts(TArray<FSoftObjectPath>& Out);

	/** bs.LoadAhead: 1 in the game. 0, for a measure of the game as it was: a client loads a hero and his armour in the
	 *  frame he comes into view, and makes his body twice. */
	static bool LoadsAhead();

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	static constexpr double HoldScreenSeconds = 10.0;
	TSharedPtr<FStreamableHandle> Held;
};
