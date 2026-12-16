#include "BSNetLine.h"
#include "BrokenSky.h"
#include "BSNetTools.h"
#include "AESGCMHandlerComponent.h"
#include "Engine/NetConnection.h"
#include "Engine/NetworkDelegates.h"
#include "HAL/IConsoleManager.h"
#include "PlatformCryptoTypes.h"
#include <atomic>

namespace
{
	std::atomic<int64> Dropped{ 0 };

	bool IsHex(const FString& Text, int32 Letters)
	{
		if (Text.Len() != Letters)
		{
			return false;
		}
		for (const TCHAR Sign : Text)
		{
			if (!((Sign >= TEXT('0') && Sign <= TEXT('9')) || (Sign >= TEXT('a') && Sign <= TEXT('f'))))
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * What the engine's component leaves to somebody on the way, and is thrown away here as if it had been lost:
	 *  - an open packet on a line that is encrypted: the engine goes on taking them, so he could send the server a command in
	 *    the player's name;
	 *  - one that cannot be read with the key: the engine takes it for a fault of the connection and ends it;
	 *  - one that came before: the engine only looks at the packet's number, and after 16384 packets (some minutes) the same
	 *    numbers come again;
	 *  - one of our own, sent back to us: both ends have the same key.
	 * And it waits for one word of the server's before it encrypts: here the first packet that can be read with the key is enough
	 * (Incoming), and the key is taken once (SetEncryptionData).
	 *
	 * The last two are known by the 12 bytes each packet begins with, which nobody without the key can change: one that is not 0,
	 * the sender's count of his packets (8 bytes, from any number on), and three more; the four that are not the count stay the
	 * same for a sender's whole line.
	 */
	class FLineComponent final : public FAESGCMHandlerComponent
	{
	public:
		virtual void SetEncryptionData(const FEncryptionData& Data) override
		{
			// (The engine gives a game its key twice: before the server says that the line is encrypted, and then. The second time
			// would give its packets another sender's bytes, and the server would take none of them.)
			if (Key != Data.Key)
			{
				Key = Data.Key;
				FAESGCMHandlerComponent::SetEncryptionData(Data);
			}
		}

		virtual void Incoming(FIncomingPacketRef Ref) override
		{
			FBitReader& Packet = Ref.Packet;
			if (Packet.GetNumBytes() <= 0)
			{
				return;
			}
			// (The first byte says which it is; the packet stands at its beginning, as the engine's own component has it.)
			const bool bOpen = Packet.GetData()[0] == 0;
			const bool bWhole = !bOpen && Packet.GetNumBytes() > IVSizeInBytes + AuthTagSizeInBytes;
			const FMark Mark = bWhole ? FMark(Packet.GetData()) : FMark();
			if (bOpen ? !IsEncryptionEnabled() : bWhole && IsNew(Mark))
			{
				FAESGCMHandlerComponent::Incoming(Ref);
				if (!Packet.IsError())
				{
					// (Nothing is left of one that came before this end had the key: it is not known whose it was.)
					if (!bOpen && Packet.GetNumBits() > 0)
					{
						Take(Mark);
						if (!IsEncryptionEnabled())
						{
							// The server encrypts already, and the packet that says so may be lost. It says so again only when it
							// hears that the first one did not come, and it hears nothing from here that is not encrypted.
							EnableEncryption();
						}
					}
					return;
				}
			}
			Packet.SetData(nullptr, 0);
			Ref.Traits.ExtendedError.Reset();
			++Dropped;
		}

		virtual void Outgoing(FBitWriter& Packet, FOutPacketTraits& Traits) override
		{
			FAESGCMHandlerComponent::Outgoing(Packet, Traits);
			if (IsEncryptionEnabled() && !Packet.IsError() && Packet.GetNumBytes() > IVSizeInBytes)
			{
				Own = FMark(Packet.GetData());
			}
		}

		// (The engine's own answer, whose code its module does not give away. Here too each connection has its own state.)
		virtual bool SupportsParallelConnectionOutgoing() const override
		{
			return true;
		}

	private:
		struct FMark
		{
			uint32 Sender = 0;                  // (0: nobody's yet; a sender's first byte is never 0)
			uint64 Count = 0;

			FMark() = default;
			explicit FMark(const uint8* Data)
				: Sender(Data[0] | Data[9] << 8 | Data[10] << 16 | static_cast<uint32>(Data[11]) << 24)
				, Count(INTEL_ORDER64(FPlatformMemory::ReadUnaligned<uint64>(Data + 1)))
			{
			}
		};

		bool IsNew(const FMark& Mark) const
		{
			const int64 Ahead = static_cast<int64>(Mark.Count - Last.Count);
			return Mark.Sender != Own.Sender && (Last.Sender == 0
				|| (Mark.Sender == Last.Sender && (Ahead > 0 || (Ahead > -Kept && !Seen[static_cast<int32>(Mark.Count % Kept)]))));
		}

		void Take(const FMark& Mark)
		{
			const int64 Ahead = static_cast<int64>(Mark.Count - Last.Count);
			if (Last.Sender == 0 || Ahead > 0)
			{
				for (int64 Step = 1; Last.Sender != 0 && Step <= FMath::Min<int64>(Ahead, Kept); ++Step)
				{
					Seen[static_cast<int32>((Last.Count + Step) % Kept)] = false;
				}
				Last = Mark;
			}
			Seen[static_cast<int32>(Mark.Count % Kept)] = true;
		}

		/** So many of the other end's last packets are known one by one; one that is later than that is lost. */
		static constexpr int32 Kept = 1024;
		TArray<uint8> Key;
		FMark Own;
		FMark Last;                             // the other end's newest
		TBitArray<> Seen = TBitArray<>(false, Kept);
	};

#if !BS_PUBLIC_BUILD
	FAutoConsoleCommand ImpostorCommand(TEXT("BSNetLineImpostor"),
		TEXT("Online test, a server with no accounts: from now on it stands for a false realm. It has no key, and lets in everybody who comes with a line's name."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (!FBSNetTools::TestsAllowed() || !IsRunningDedicatedServer())
			{
				return;
			}
			FNetDelegates::OnReceivedNetworkEncryptionToken.BindLambda([](const FString&, const FOnEncryptionKeyResponse& Delegate)
			{
				if (UNetConnection* Connection = Cast<UNetConnection>(const_cast<UObject*>(Delegate.GetUObject())))
				{
					Connection->SendChallengeControlMessage();
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetLineImpostor: a game came with a line's name, and is told to go on without a key"));
				}
			});
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetLineImpostor: this server stands for a false realm"));
		}));
#endif
}

FEncryptionKeyResponse FBSNetLine::ReadKey(const FString& Text)
{
	FEncryptionKeyResponse Out(EEncryptionResponse::NoKey, TEXT("no key for this line"));
	if (IsHex(Text, FAESGCMHandlerComponent::KeySizeInBytes * 2))
	{
		Out.EncryptionData.Key.SetNumZeroed(FAESGCMHandlerComponent::KeySizeInBytes);
		HexToBytes(Text, Out.EncryptionData.Key.GetData());
		Out.Response = EEncryptionResponse::Success;
		Out.ErrorMsg.Reset();
	}
	return Out;
}

bool FBSNetLine::IsName(const FString& Text)
{
	return IsHex(Text, 32);
}

int64 FBSNetLine::CountDropped()
{
	return Dropped.load();
}

UBSNetLineFactory::UBSNetLineFactory(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedPtr<HandlerComponent> UBSNetLineFactory::CreateComponentInstance(FString& Options)
{
	return MakeShared<FLineComponent>();
}
