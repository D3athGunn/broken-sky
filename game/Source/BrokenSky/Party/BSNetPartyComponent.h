#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "BSNetPartyComponent.generated.h"

class AController;
class APlayerState;
class UWorld;

/** One member of a party as the server sends it to each member: who he is, and the numbers of his frame. */
USTRUCT()
struct FBSNetPartyMember
{
	GENERATED_BODY()

	/** His player's state (every client has every player's): his body, when it is on this machine, is its pawn. */
	UPROPERTY()
	TObjectPtr<APlayerState> Player;

	/** Who his hero is (the server's check of it, ABSPlayerState), for a frame before that state has come. */
	UPROPERTY()
	FString Name;

	UPROPERTY()
	FName RaceId;

	UPROPERTY()
	FName ClassId;

	UPROPERTY()
	bool bFemale = false;

	/** The numbers of his frame, as the server has them (read from his body here when it is on this machine). */
	UPROPERTY()
	int32 Level = 1;

	UPROPERTY()
	float Health = 0.f;

	UPROPERTY()
	float MaxHealth = 0.f;

	UPROPERTY()
	bool bDead = false;

	/** An AI player who fills a place (the server's word: his player's state may not be here). */
	UPROPERTY()
	bool bFiller = false;

	/** His hero is in the world (one who is between two heroes, or coming in, has no place). */
	UPROPERTY()
	bool bHere = false;

	/** Where his hero stands, to the centimetre (how far he is, while his body is not on this machine). */
	UPROPERTY()
	FVector_NetQuantize Place = FVector::ZeroVector;
};

/** What waits for a player's answer: another invites him into his party, or asks to be let into the one he leads. */
USTRUCT()
struct FBSNetPartyCall
{
	GENERATED_BODY()

	/** The server's number of it: his answer names it. */
	UPROPERTY()
	int32 Number = 0;

	/** He asks to be let in (else he invites). */
	UPROPERTY()
	bool bAsksToJoin = false;

	/** Who it is: his hero, for a window that names and shows him. */
	UPROPERTY()
	FString Name;

	UPROPERTY()
	FName RaceId;

	UPROPERTY()
	FName ClassId;

	UPROPERTY()
	bool bFemale = false;

	UPROPERTY()
	int32 Level = 1;
};

/** A player's party as the server sends it to him alone. */
USTRUCT()
struct FBSNetPartyState
{
	GENERATED_BODY()

	/** The server's number of his party; 0: he is in none. */
	UPROPERTY()
	int32 Party = 0;

	/** Its members in the party's order, he himself among them: the first leads it. */
	UPROPERTY()
	TArray<FBSNetPartyMember> Members;

	/** What waits for his own answer, the oldest first (also while he is in no party). */
	UPROPERTY()
	TArray<FBSNetPartyCall> Calls;
};

/**
 * A player's party online (piece G), as a part of his controller: the server puts it there when he first joins a
 * party, or is first asked something, and keeps it up to date (UBSPartySubsystem), and only his own client is sent it. Single player has none.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSNetPartyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSNetPartyComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The server: this player's, made the first time it is asked for. */
	static UBSNetPartyComponent* Ensure(AController* Controller);

	/** This player's if he has one (the server: anyone's; a client: its own). */
	static UBSNetPartyComponent* Of(const AController* Controller);

	/** A client joined to a server: its own player's, if the server has sent it. */
	static const UBSNetPartyComponent* Local(const UWorld* World);

	const FBSNetPartyState& GetState() const { return State; }

	/** The server: what his client is sent next. */
	void SetState(const FBSNetPartyState& NewState) { State = NewState; }

private:
	UPROPERTY(Replicated)
	FBSNetPartyState State;
};
