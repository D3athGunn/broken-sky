#pragma once

#include "CoreMinimal.h"
#include "BSTypes.generated.h"

class UStaticMesh;

/**
 * Who a hero is: the player's own character and every AI player carry one.
 * Name plates, chat, parties and guilds read it. Ids are the snake_case ids of the design data.
 */
USTRUCT(BlueprintType)
struct FBSHeroIdentity
{
	GENERATED_BODY()

	/** The name on the name plate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FString Name;

	/** Guild name, empty for none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FString Guild;

	/** light_elf, dark_elf, human, orc or draconid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FName RaceId;

	/** A class id from the design data. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FName ClassId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	bool bFemale = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	int32 Level = 1;

	/** True for the one hero a person plays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	bool bIsPlayer = false;
};

/** Where on a hero a carried piece belongs. */
UENUM(BlueprintType)
enum class EBSGearSlot : uint8
{
	MainHand,
	OffHand,
	/** Worn and never drawn: a quiver. */
	Worn,
};

/** One thing a hero carries right now, as the interface reads it (ABSHeroCharacter::GetCarriedGear). */
USTRUCT(BlueprintType)
struct FBSCarriedPiece
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Gear")
	EBSGearSlot Slot = EBSGearSlot::MainHand;

	/** The design's item id (it_watchmans_sword); none if the piece is no item (the quiver). */
	UPROPERTY(BlueprintReadOnly, Category = "Gear")
	FName ItemId;

	UPROPERTY(BlueprintReadOnly, Category = "Gear")
	TObjectPtr<UStaticMesh> Mesh;

	/** True while it is in the hand; false while it is stowed (a worn piece is never drawn). */
	UPROPERTY(BlueprintReadOnly, Category = "Gear")
	bool bDrawn = false;

	/** The socket of the body it sits on now. */
	UPROPERTY(BlueprintReadOnly, Category = "Gear")
	FName Socket;
};
