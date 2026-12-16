#include "BSPlayerState.h"
#include "BSNet.h"
#include "Net/UnrealNetwork.h"

void ABSPlayerState::SetHero(const FBSHeroIdentity& Checked)
{
	if (!HasAuthority())
	{
		return;
	}
	Hero = Checked;
	// The flag for "the one hero a person plays on this machine" is each machine's own.
	Hero.bIsPlayer = false;
	HeroSerial = HeroSerial == 255 ? 1 : HeroSerial + 1;
	if (!FBSNet::IsSinglePlayer(GetWorld()))
	{
		SetPlayerName(Hero.Name);   // (what the engine shows and sends as his name: never what his client came with)
	}
	ForceNetUpdate();
}

void ABSPlayerState::SetGroupPart(EBSPartyPart Part)
{
	if (HasAuthority() && GroupPart != static_cast<uint8>(Part))
	{
		GroupPart = static_cast<uint8>(Part);
		ForceNetUpdate();
	}
}

void ABSPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// His id is his own business. Without an online service it holds his computer's name, and the engine sends every
	// player's to everyone (piece X, 13 Dec 2026).
	ResetReplicatedLifetimeProperty(StaticClass(), APlayerState::StaticClass(), FName(TEXT("UniqueId")), COND_OwnerOnly, OutLifetimeProps);
	DOREPLIFETIME(ABSPlayerState, Hero);
	DOREPLIFETIME(ABSPlayerState, HeroSerial);
	DOREPLIFETIME(ABSPlayerState, GroupPart);
}
