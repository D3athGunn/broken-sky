#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BSGameMode.generated.h"

/**
 * The zone's game mode: one hero for the player, the game's own player controller.
 *
 * Online (stage 1; the wiki page tech-online, step 3) it is the server's: it greets each player who joins, gives each
 * hero a free spot of his own round the player start (the level has one start and is not changed), and says who left.
 * The game state and the player state are the online game's (Net/BSGameState.h, Net/BSPlayerState.h); in single
 * player they are there and say nothing.
 */
UCLASS()
class BROKENSKY_API ABSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABSGameMode();

	/** A player always gets a hero. When something stands on the player start the hero is moved clear of it if
	 *  that is possible, and spawned regardless (the engine's own way gives up and leaves the player with no pawn). */
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

	/** The player start, also when nobody finds room on it (piece V, 13 Dec 2026): each hero gets his spot round it afterwards. */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** Loads every hero body and mount before play begins, so none is loaded when its first wearer walks up. */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	virtual void InitGameState() override;

	virtual void BeginPlay() override;

	/** Online with the accounts service (stage 5, Net/BSNetRealm.h): a player logs in with the ticket the service gave him,
	 *  and only once the service has said yes to it. Without the service both do what the engine does. */
	virtual void PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;

	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/** Piece L (12 Dec 2026): a public build (BS_PUBLIC_BUILD) allows no cheats at all; every other build as the engine does. */
	virtual bool AllowCheats(APlayerController* P) override;

	/** Online nobody stops the world, whatever asks for it (piece X, 13 Dec 2026). */
	virtual bool AllowPausing(APlayerController* PC = nullptr) override;

private:
	/** Online: the first spot round Start where a hero's capsule stands free on ground he can walk on; Start itself if it is free, or if none is. */
	FVector FreeSpotNear(const FVector& Start, float Yaw) const;

	/** Empties two of the engine's lists that only ever grow in this game (piece V, 13 Dec 2026). Every world but a client's,
	 *  single player too. */
	void EmptyEngineLists();

	FTimerHandle EngineListsTimer;

	/** The bodies, mounts and their animation classes, held for as long as the level runs. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> PreloadedBodies;
};
