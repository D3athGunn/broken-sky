// The AI players who fill a real player's party on a dedicated server (piece Z of the online plan, lane gear, 12 Dec 2026;
// the rules of who is in which party are the server's parties', Party/BSPartySubsystem.h: here is only what they do there).
//
// Single player's party is the player's alone, and its code (BSAIPlayerFight.cpp, the follower's walk in BSAIPlayerMove.cpp)
// speaks of "the player": his place, his unit of combat, what he fights, the members. A server has many such parties. Each
// has its own set of those values here (FHeroParty); while the crowd works for one of them (FHeroPartyScope) they stand in
// the places single player's code reads, and go back after it. So a member on a server fights by the very rules of single
// player, and single player itself runs none of this.
//
// He follows and fights for the first of the party's players, its leader. What bites any of its players is his to fight, and
// whoever of them is hurt is his to mend. What he kills is for those of its players who are near it, and with none of them
// there for nobody (UBSCombatSubsystem::NoteDeath); he takes no share (BSPartySubsystem.h). Every client sees his health, his casts and his blows as it sees a player's: his hero's
// UBSNetUnitComponent sends the unit the crowd gave him, from when he joins until he leaves.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BrokenSky.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"

// ------------------------------------------------------------------------------------------------ whose party "the player's" is now

UBSAIPlayerSubsystem::FHeroPartyScope::FHeroPartyScope(UBSAIPlayerSubsystem& InSelf, int32 PartyId)
	: Self(InSelf)
{
	const int32 Wanted = PartyId > 0 ? Self.HeroParties.IndexOfByPredicate([PartyId](const FHeroParty& Each) { return Each.Id == PartyId; }) : INDEX_NONE;
	if (Wanted == INDEX_NONE || Wanted == Self.HeroPartyIn)
	{
		return;   // (single player's own party; or the work for this party has begun already)
	}
	Index = Wanted;
	Outer = Self.HeroPartyIn;
	if (Outer != INDEX_NONE)
	{
		Swap(Outer);
	}
	Swap(Index);
	Self.HeroPartyIn = Index;
}

UBSAIPlayerSubsystem::FHeroPartyScope::~FHeroPartyScope()
{
	if (Index != INDEX_NONE)
	{
		Swap(Index);
		if (Outer != INDEX_NONE)
		{
			Swap(Outer);
		}
		Self.HeroPartyIn = Outer;
	}
}

void UBSAIPlayerSubsystem::FHeroPartyScope::Swap(int32 Which)
{
	FHeroParty& Its = Self.HeroParties[Which];
	::Swap(Self.PlayerParty, Its.Party);
	::Swap(Self.PartyThreats, Its.Threats);
	::Swap(Self.PartyAssist, Its.Assist);
	::Swap(Self.bPlayerFights, Its.bFights);
	::Swap(Self.PartyCalmSince, Its.CalmSince);
	::Swap(Self.bHasPlayer, Its.bHere);
	::Swap(Self.PlayerPos, Its.Pos);
	::Swap(Self.PlayerYaw, Its.Yaw);
	::Swap(Self.PlayerSpeed, Its.Speed);
	::Swap(Self.bPlayerMounted, Its.bMounted);
}

UBSCombatComponent* UBSAIPlayerSubsystem::PartyLeaderUnit() const
{
	if (HeroParties.IsValidIndex(HeroPartyIn))
	{
		const TArray<TWeakObjectPtr<APawn>>& Heroes = HeroParties[HeroPartyIn].Heroes;
		return Heroes.Num() > 0 ? UBSCombatSubsystem::GetCombatOf(Heroes[0].Get()) : nullptr;
	}
	const UBSCombatSubsystem* Combat = bServerCrowd ? nullptr : UBSCombatSubsystem::Get(this);
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

// ------------------------------------------------------------------------------------------------ IBSPartyFillers

int32 UBSAIPlayerSubsystem::FindFiller(const AActor* Hero, const FString& Name) const
{
	if (!bServerCrowd || !PartRunsHere(EBSAIOnlinePart::PartyFight, false))
	{
		return INDEX_NONE;
	}
	if (Hero)
	{
		const APawn* Body = Cast<APawn>(Hero);
		const ABSAIPlayerController* Controller = Body ? Cast<ABSAIPlayerController>(Body->GetController()) : nullptr;
		const int32 Id = Controller ? Controller->AIPlayerId : INDEX_NONE;
		return Players.IsValidIndex(Id) && Players[Id].Hero.Get() == Hero ? Id : INDEX_NONE;
	}
	const FBSAIPlayer* Found = Name.IsEmpty() ? nullptr : Players.FindByPredicate([&Name](const FBSAIPlayer& P) { return P.bOnline && P.Entry.Identity.Name.Equals(Name, ESearchCase::IgnoreCase); });
	return Found ? Found->Id : INDEX_NONE;
}

bool UBSAIPlayerSubsystem::StaysHere(int32 Filler) const
{
	return bServerCrowd && PartRunsHere(EBSAIOnlinePart::PartyFight, false) && Players.IsValidIndex(Filler) && Players[Filler].bOnline && Players[Filler].Activity != EBSAIActivity::LoggingOut;
}

bool UBSAIPlayerSubsystem::Fills(int32 Filler, int32 PartyId) const
{
	return bServerCrowd && PartyId > 0 && Players.IsValidIndex(Filler) && Players[Filler].bInPlayerParty && Players[Filler].HeroParty == PartyId;
}

bool UBSAIPlayerSubsystem::MayFill(int32 Filler) const
{
	if (!StaysHere(Filler))
	{
		return false;
	}
	const FBSAIPlayer& P = Players[Filler];
	return !P.bInPlayerParty && !P.bGliding && !(P.Controller.IsValid() && P.Controller->IsFlying());
}

int32 UBSAIPlayerSubsystem::PickFiller(const APawn* Near) const
{
	int32 Best = INDEX_NONE;
	double BestSquare = TNumericLimits<double>::Max();
	for (const FBSAIPlayer& P : Players)
	{
		// (Those who already belong together, an AI party or a talking circle, are left there while there is anybody else.)
		const double Apart = Near ? FVector::DistSquared2D(P.Pos, Near->GetActorLocation()) : TNumericLimits<double>::Max();
		const double Square = (P.Party != INDEX_NONE || P.Gathering != INDEX_NONE) ? Apart + FMath::Square(1.0e7) : Apart;
		if (Near && Square < BestSquare && MayFill(P.Id))
		{
			BestSquare = Square;
			Best = P.Id;
		}
	}
	return Best;
}

bool UBSAIPlayerSubsystem::DescribeFiller(int32 Filler, FBSFillerState& Out) const
{
	if (!Players.IsValidIndex(Filler))
	{
		return false;
	}
	const FBSAIPlayer& P = Players[Filler];
	Out.Name = P.Entry.Identity.Name;
	Out.RaceId = P.Entry.Identity.RaceId;
	Out.ClassId = P.Entry.Identity.ClassId;
	Out.bFemale = P.Entry.Identity.bFemale;
	Out.Level = P.Entry.Identity.Level;
	Out.Place = P.Pos;
	Out.State = P.Hero.IsValid() ? P.Hero->GetPlayerState() : nullptr;
	FBSAIPartyMemberState Has;
	if (GetPartyMemberState(Filler, Has))
	{
		Out.Level = Has.Level;
		Out.Health = Has.Health;
		Out.MaxHealth = Has.MaxHealth;
		Out.bDead = Has.bDead;
	}
	return true;
}

bool UBSAIPlayerSubsystem::SetParties(const TArray<FBSFilledParty>& Filled)
{
	if (!bServerCrowd)
	{
		return true;
	}
	if (!ensureMsgf(HeroPartyIn == INDEX_NONE, TEXT("AI players: the parties were told while one of them was in hand")))
	{
		return false;   // (the parties tell it again on the next tick)
	}
	// Who is out of his party, or whose party is no more, goes his own way again.
	for (int32 Index = HeroParties.Num() - 1; Index >= 0; --Index)
	{
		const FBSFilledParty* Still = Filled.FindByPredicate([this, Index](const FBSFilledParty& Each) { return Each.Id == HeroParties[Index].Id; });
		const TArray<int32> Members = HeroParties[Index].Party.Members;
		for (const int32 Id : Members)
		{
			if (!Still || !Still->Fillers.Contains(Id))
			{
				UE_LOG(LogBrokenSky, Display, TEXT("AI players (server): %s fills party %d no more"), *Players[Id].Entry.Identity.Name, HeroParties[Index].Id);
				SetInPlayerParty(Id, false);
			}
		}
		if (!Still)
		{
			HeroParties.RemoveAt(Index);
		}
	}
	for (const FBSFilledParty& Each : Filled)
	{
		FHeroParty* Its = HeroParties.FindByPredicate([&Each](const FHeroParty& Was) { return Was.Id == Each.Id; });
		if (!Its)
		{
			Its = &HeroParties.AddDefaulted_GetRef();
			Its->Id = Each.Id;
			Its->CalmSince = Now;
		}
		Its->Heroes = Each.Heroes;
		ReadPartyLeader(*Its);
		CreditParty(*Its);   // (at once: the leader may have gone since)
		for (const int32 Id : Each.Fillers)
		{
			if (!Its->Party.Members.Contains(Id) && MayFill(Id))
			{
				FBSAIPlayer& P = Players[Id];
				P.HeroParty = Each.Id;
				bool bIn = false;
				{
					const FHeroPartyScope Scope(*this, Each.Id);
					bIn = SetInPlayerParty(Id, true);
				}
				if (!bIn)
				{
					P.HeroParty = 0;   // (Fills says so, and the parties have him out again)
					continue;
				}
				UE_LOG(LogBrokenSky, Display, TEXT("AI players (server): %s fills a place in party %d (filler %d of it), and follows %s"), *P.Entry.Identity.Name, Each.Id, Its->Party.Members.Num(),
					Each.Heroes.Num() > 0 && Each.Heroes[0].IsValid() ? *IBSHeroPawn::NameOf(Each.Heroes[0].Get()) : TEXT("its leader, who has no hero now"));
			}
		}
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ once a frame

void UBSAIPlayerSubsystem::ReadPartyLeader(FHeroParty& Its) const
{
	// (As ReadPlayer does it for single player's one hero.)
	const ACharacter* Hero = Its.Heroes.Num() > 0 ? Cast<ACharacter>(Its.Heroes[0].Get()) : nullptr;
	Its.bHere = Hero != nullptr;
	if (!Hero)
	{
		return;   // (his last place stays: his party stands there until he has a hero again)
	}
	Its.Pos = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	Its.Yaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	Its.Speed = static_cast<float>(Hero->GetVelocity().Size2D());
	const UBSMountComponent* Mount = Hero->FindComponentByClass<UBSMountComponent>();
	Its.bMounted = Mount && Mount->HasMount();
}

void UBSAIPlayerSubsystem::CreditParty(const FHeroParty& Its)
{
	UBSCombatComponent* For = nullptr;
	for (const TWeakObjectPtr<APawn>& Hero : Its.Heroes)
	{
		For = For ? For : UBSCombatSubsystem::GetCombatOf(Hero.Get());
	}
	for (const int32 Id : Its.Party.Members)
	{
		UBSCombatComponent* Unit = Players[Id].Unit.Get();
		if (Unit && Unit->GetCreditTo() != For)
		{
			Unit->SetCreditTo(For);
		}
	}
}

void UBSAIPlayerSubsystem::UpdateHeroParties(float DeltaTime)
{
	for (int32 Index = 0; Index < HeroParties.Num(); ++Index)
	{
		ReadPartyLeader(HeroParties[Index]);
		CreditParty(HeroParties[Index]);   // (before they fight: whoever leads now)
		const FHeroPartyScope Scope(*this, HeroParties[Index].Id);
		UpdatePartyFight(DeltaTime);
	}
}

FString UBSAIPlayerSubsystem::ServerPartySummary() const
{
	FString Who;
	for (const FHeroParty& Its : HeroParties)
	{
		Who += FString::Printf(TEXT("%sparty %d of %s:"), Who.IsEmpty() ? TEXT("") : TEXT("; "), Its.Id, Its.Heroes.Num() > 0 && Its.Heroes[0].IsValid() ? *IBSHeroPawn::NameOf(Its.Heroes[0].Get()) : TEXT("nobody here"));
		for (const int32 Id : Its.Party.Members)
		{
			const FBSAIPlayer& P = Players[Id];
			Who += FString::Printf(TEXT(" %s %.0f%%%s %.0f m"), *P.Entry.Identity.Name, P.HealthShare * 100.f, P.bFallen ? TEXT(" fallen") : P.bFighting ? TEXT(" fights") : TEXT(""), FVector::Dist2D(P.Pos, Its.Pos) / 100.0);
		}
	}
	return Who.IsEmpty() ? FString(TEXT("no party has an AI player in it")) : Who;
}
