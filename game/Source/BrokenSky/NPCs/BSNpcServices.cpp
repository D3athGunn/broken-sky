// What a person offers besides quests (task items-001, point 5, 3 Dec 2026): a trader sells (npcs.json "sells"), a
// trainer teaches a class ("teaches"), and the data's "service" names what else the game really does when the hero
// talks to them (guild: the guild book). The design's own words ("services") are words only and are not read here.
// The interface marks these people (UI/BSUIServices.cpp).

#include "BSNpcSubsystem.h"
#include "BSNpcTypes.h"

namespace
{
	const FName NpcServiceTrader(TEXT("trader"));
	const FName NpcServiceTrainer(TEXT("trainer"));
}

bool UBSNpcSubsystem::HasService(FName NpcId, FName Service) const
{
	if (NpcId.IsNone() || Service.IsNone())
	{
		return false;
	}
	const_cast<UBSNpcSubsystem*>(this)->EnsureData();
	const FBSNpcSpec* Spec = Data.FindNpc(NpcId);
	if (!Spec)
	{
		return false;
	}
	if (Service == NpcServiceTrader)
	{
		return Spec->Sells.Num() > 0;
	}
	if (Service == NpcServiceTrainer)
	{
		return !Spec->Teaches.IsNone();
	}
	return Spec->GameServices.Contains(Service);
}

void UBSNpcSubsystem::GetServices(FName NpcId, TArray<FName>& OutServices) const
{
	OutServices.Reset();
	if (NpcId.IsNone())
	{
		return;
	}
	const_cast<UBSNpcSubsystem*>(this)->EnsureData();
	const FBSNpcSpec* Spec = Data.FindNpc(NpcId);
	if (!Spec)
	{
		return;
	}
	if (!Spec->Teaches.IsNone())
	{
		OutServices.Add(NpcServiceTrainer);
	}
	if (Spec->Sells.Num() > 0)
	{
		OutServices.Add(NpcServiceTrader);
	}
	for (const FName& Service : Spec->GameServices)
	{
		OutServices.AddUnique(Service);
	}
}
