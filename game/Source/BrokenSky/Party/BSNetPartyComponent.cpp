#include "BSNetPartyComponent.h"
#include "BSNet.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

UBSNetPartyComponent::UBSNetPartyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBSNetPartyComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// His party is his own: no other player's client is sent who is in it, nor its numbers.
	DOREPLIFETIME_CONDITION(UBSNetPartyComponent, State, COND_OwnerOnly);
}

UBSNetPartyComponent* UBSNetPartyComponent::Ensure(AController* Controller)
{
	if (!Controller || !Controller->HasAuthority())
	{
		return nullptr;
	}
	if (UBSNetPartyComponent* Found = Of(Controller))
	{
		return Found;
	}
	// (Made on the server as he first joins a party, and sent to his client as a part of his controller.)
	UBSNetPartyComponent* Made = NewObject<UBSNetPartyComponent>(Controller, TEXT("NetParty"));
	Made->SetIsReplicated(true);
	Made->RegisterComponent();
	return Made;
}

UBSNetPartyComponent* UBSNetPartyComponent::Of(const AController* Controller)
{
	return Controller ? Controller->FindComponentByClass<UBSNetPartyComponent>() : nullptr;
}

const UBSNetPartyComponent* UBSNetPartyComponent::Local(const UWorld* World)
{
	if (!FBSNet::IsJoinedClient(World))
	{
		return nullptr;
	}
	const APlayerController* Controller = World->GetFirstPlayerController();
	return Controller && Controller->IsLocalController() ? Of(Controller) : nullptr;
}
