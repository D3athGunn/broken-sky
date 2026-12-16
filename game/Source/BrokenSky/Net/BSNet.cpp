// FBSNet's one function with a body (online-a-001; lane online's of 8 Dec 2026): it reaches the player's state, which
// only Net/ knows, so that a rule elsewhere (the guild book) never names that class.

#include "BSNet.h"
#include "BSHeroPawn.h"
#include "BSPlayerState.h"

void FBSNet::ShareIdentity(APawn* Hero)
{
	if (!Hero || IsSinglePlayer(Hero->GetWorld()) || IsJoinedClient(Hero->GetWorld()))
	{
		return;
	}
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	ABSPlayerState* State = Hero->GetPlayerState<ABSPlayerState>();
	if (Body && State)
	{
		State->SetHero(Body->GetIdentity());
	}
}
