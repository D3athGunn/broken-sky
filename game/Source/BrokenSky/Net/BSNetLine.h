#pragma once

#include "CoreMinimal.h"
#include "HandlerComponentFactory.h"
#include "BSNetLine.generated.h"

class UNetConnection;
struct FEncryptionKeyResponse;

/**
 * The line between a game and its realm, encrypted (online, piece BB). The packets are the engine's own AES-256-GCM
 * (its plugin AESGCMHandlerComponent); this is what it leaves open, and the key's way.
 *
 * The way in (server/CONTRACT.md, /enter and /realm/line): the accounts service gives the game a ticket, the line's name
 * and the line's key, over the service's own line. The game goes to the realm with the line's name only; the realm asks the
 * service for the key of that name, turns the encryption on and says so; and only then does the game say its ticket. So
 * nobody on the way reads a ticket, a key or a word that is said in the realm, and a server that does not have the key
 * never sees the ticket: the game leaves one that lets him in without it. A game without a service (a test on this machine) has no line's name and goes as before.
 */
namespace FBSNetLine
{
	/** The service's key (64 letters 0-9 a-f) as the engine wants it; not a success when it is none. */
	FEncryptionKeyResponse ReadKey(const FString& Text);

	/** Is it a line's name (32 letters 0-9 a-f)? The client writes it himself. */
	bool IsName(const FString& Text);

	/** Packets thrown away in this process since its start: open ones on a line that is encrypted, ones that cannot be read with its
	 *  key, and true ones that came before. */
	int64 CountDropped();
}

/** Makes the component of every connection: DefaultEngine.ini, [PacketHandlerComponents] EncryptionComponent. */
UCLASS()
class UBSNetLineFactory : public UHandlerComponentFactory
{
	GENERATED_BODY()

public:
	UBSNetLineFactory(const FObjectInitializer& ObjectInitializer);
	virtual TSharedPtr<HandlerComponent> CreateComponentInstance(FString& Options) override;
};
