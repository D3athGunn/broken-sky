// The AI players online (piece F of the online plan, lane fx, 9 Dec 2026; the plan is on the wiki page tech-online).
//
// The crowd runs where the world's rules run: in single player as it always did, and on a dedicated server as the
// server's own when UBSAIPlayerSettings::bOnServer is on. A client joined to a server runs no crowd: it sees the
// server's. Lane online's answer of 9 Dec named the way:
//   - A body is the hero the crowd already makes (SpawnBody: SpawnActorDeferred<ABSHeroCharacter>, then an
//     ABSAIPlayerController that possesses it). Made on the server it is a replicated character: every client gets a
//     copy, and the engine moves it from the server's own movement (the controller drives it there).
//   - Who he is reaches every client through a bot's player state (ABSPlayerState, IsABot), whose SetHero the server
//     calls with his identity; each machine's UBSNetHeroComponent::TickIdentity puts it on the body (his name, people,
//     class, level, guild). Nothing in Net/ is changed for it.
//   - "Near" is near any real player's hero: the levels of detail and the bodies follow every hero on the server, not
//     one local player. A server has no player of its own, so nothing of "the player" runs there (greetings, invitations,
//     the party, the rule that nobody of the crowd is his twin).
//   - What is not online yet stays shut on the server by the one check PartRunsHere (EBSAIOnlinePart): the party's fight,
//     a later step. Open since piece N (12 Dec 2026): riding and the wing (BSAIPlayerRideOnline.cpp), his emotes and the
//     sit (BSAIPlayerEmotesOnline.cpp), through the hero's emote and seat components, as a player's are. Since piece S he
//     talks (BSAIPlayerChatOnline.cpp).
// A joined client puts each AI body the server sent in the crowd's clothes (UBSWornComponent's crowd rows, by his name
// and level), at his height and in his colours (DressMesh), from its own copy of the roster: the same data and the same
// draws as the server's, so every window shows him alike.
//
// The test word BSAINetSee writes what this machine has of the AI bodies near its hero, with its checks (its words are
// at the end of this file; the test is Tools/Tests/online_aiplayers_a.txt and _b.txt). No client asks the server for
// anything here: a cheater has nothing to send.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSEmoteComponent.h"
#include "BSGameSettings.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSNetHeroComponent.h"
#include "BSNet.h"
#include "BSPlayerState.h"
#include "BrokenSky.h"
#include "Gear/BSWornComponent.h"
#include "Items/BSItemTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"

namespace
{
	const FName OnlineBodyTag(TEXT("AIPlayer"));

	/** The worn items on a body (item ids, the same on every machine), and how many there are. */
	int32 WornCount(const ACharacter* Hero, FString* OutWords = nullptr)
	{
		const UBSWornComponent* Worn = Hero ? Hero->FindComponentByClass<UBSWornComponent>() : nullptr;
		int32 Count = 0;
		for (int32 Slot = 1; Worn && Slot < static_cast<int32>(EBSEquipSlot::Count); ++Slot)
		{
			const FName Item = Worn->GetWorn(static_cast<EBSEquipSlot>(Slot));
			if (!Item.IsNone())
			{
				++Count;
				if (OutWords)
				{
					// The slot and the item: a piece in another slot is another look.
					const UEnum* Slots = StaticEnum<EBSEquipSlot>();
					OutWords->Append(OutWords->IsEmpty() ? TEXT("") : TEXT("+"));
					OutWords->Append(FString::Printf(TEXT("%s=%s"), Slots ? *Slots->GetNameStringByValue(Slot) : *FString::FromInt(Slot), *Item.ToString()));
				}
			}
		}
		return Count;
	}
}

// ------------------------------------------------------------------------------------------------ where it runs

bool UBSAIPlayerSubsystem::RunsCrowdHere() const
{
	const UWorld* World = GetWorld();
	if (FBSNet::IsSinglePlayer(World))
	{
		return true;
	}
	return FBSNet::IsDedicatedServer(World) && Settings && Settings->bOnServer;
}

bool UBSAIPlayerSubsystem::PartRunsHere(EBSAIOnlinePart Part, bool bRequest) const
{
	if (FBSNet::IsSinglePlayer(GetWorld()))
	{
		return true;   // single player: all of it
	}
	if (Part == EBSAIOnlinePart::Emotes && Settings && Settings->bEmotesOnServer && FBSNet::IsDedicatedServer(GetWorld()))
	{
		return true;   // through the hero's emote component, which every client shows (BSAIPlayerEmotesOnline.cpp, piece N)
	}
	if (Part == EBSAIOnlinePart::Sit && Settings && Settings->bSitOnServer && FBSNet::IsDedicatedServer(GetWorld()))
	{
		return true;   // a seat through the hero's seat component, the ground through his emote component (the same file)
	}
	if (Part == EBSAIOnlinePart::Ride && bServerCrowd && Settings && Settings->bRideOnServer)
	{
		return true;   // open on a server since piece N: TellRiders puts his own mount on the wire (BSAIPlayerRideOnline.cpp)
	}
	if (Part == EBSAIOnlinePart::Glide && bServerCrowd && Settings && Settings->bGlideOnServer)
	{
		return true;   // the same for the wing: TellGliders
	}
	if (Part == EBSAIOnlinePart::PartyFight && Settings && Settings->bPartyOnServer && FBSNet::IsDedicatedServer(GetWorld()))
	{
		return true;   // a place in a real players' party, as the server's parties say it (BSAIPlayerPartyOnline.cpp, piece Z)
	}
	if (Part == EBSAIOnlinePart::Chat && bServerCrowd && Settings && Settings->bChatOnServer)
	{
		return true;   // to each player who hears it, in his own language (BSAIPlayerChatOnline.cpp, piece S)
	}
	const int32 Index = static_cast<int32>(Part);
	if (bRequest && Index >= 0 && Index < UE_ARRAY_COUNT(ShutAsked))
	{
		++ShutAsked[Index];   // an AI player asked for it here, where it is shut (the server's line says how often)
	}
	// A joined client runs no crowd: a call that reaches the crowd from elsewhere finds every part shut there too. On a
	// server, each part says yes here once it works there (and its test shows it in every window).
	switch (Part)
	{
	case EBSAIOnlinePart::Ride:         // (a joined client's, and a server's with bRideOnServer off; else open, above)
	case EBSAIOnlinePart::Glide:        // (the same: bGlideOnServer)
	case EBSAIOnlinePart::Sit:          // (the same: bSitOnServer)
	case EBSAIOnlinePart::Emotes:       // (the same: bEmotesOnServer)
	case EBSAIOnlinePart::Chat:         // (the same: bChatOnServer)
	case EBSAIOnlinePart::PartyFight:   // (the same: bPartyOnServer)
	default:
		return false;
	}
}

bool UBSAIPlayerSubsystem::NoteShutRan(EBSAIOnlinePart Part, const FString& Who, const TCHAR* What, bool bOwnClip) const
{
	if (bOwnClip ? FBSNet::IsSinglePlayer(GetWorld()) : PartRunsHere(Part))
	{
		return false;
	}
	++ShutRanCount;
	if (ShutRanCount <= 20)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("AI players: %s %s, which is shut here (no client would see it): a way round PartRunsHere"), *Who, What);
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ the server's crowd

void UBSAIPlayerSubsystem::ReadServerHeroes()
{
	ServerHeroes.Reset();
	UWorld* World = GetWorld();
	if (!bServerCrowd || !World)
	{
		return;
	}
	// Every joined player's hero (an AI player's controller is not a player controller).
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Pawn);
		if (Body)
		{
			ServerHeroes.Emplace(Body->GetIdentity().Name, Pawn->GetActorLocation());
		}
	}
}

void UBSAIPlayerSubsystem::LeaveNamesTo(const TArray<FString>& Names)
{
	const TSet<FString> New(Names);
	PlayersNames.Append(New);
	for (FBSAIPlayer& P : Players)
	{
		if (New.Contains(P.Entry.Identity.Name))
		{
			const bool bWasHere = P.bOnline;
			FinishLogout(P, false);   // (at once: the hero may be at the door. Login, the one way in, lets him in no more)
			UE_LOG(LogBrokenSky, Display, TEXT("AI players (server): %s %s: a player's hero has that name (%d online)"), *P.Entry.Identity.Name,
				P.bOnline ? TEXT("DID NOT GO") : bWasHere ? TEXT("went") : TEXT("stays away"), OnlineCount);
		}
	}
}

bool UBSAIPlayerSubsystem::IsCrowdName(const FString& Name) const
{
	return !PlayersNames.Contains(Name) && Players.ContainsByPredicate([&Name](const FBSAIPlayer& P) { return P.Entry.Identity.Name.Equals(Name, ESearchCase::IgnoreCase); });
}

int32 UBSAIPlayerSubsystem::CountRealmSeats() const
{
	// A real player is one whose connection has a controller here: he has joined, his hero may still be on its way.
	// (An AI player's controller is not a player controller; a hero whose player has gone is no player.)
	int32 Real = 0;
	const UWorld* World = GetWorld();
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		Real += It->IsValid() ? 1 : 0;
	}
	return FMath::Clamp(Settings->RealmPlayers - Real, 0, Players.Num());
}

void UBSAIPlayerSubsystem::FollowRealPlayers()
{
	const int32 Seats = CountRealmSeats();
	if (Seats == OnlineTarget)
	{
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server): the realm is filled up to %d players: %d AI players are wanted (%d before), %d are online"),
		Settings->RealmPlayers, Seats, OnlineTarget, OnlineCount);
	OnlineTarget = Seats;
}

float UBSAIPlayerSubsystem::DistanceToWatcher(const FVector& Pos) const
{
	if (!bServerCrowd)
	{
		return bHasPlayer ? static_cast<float>(FVector::Dist2D(Pos, PlayerPos)) : 1.e9f;
	}
	double Best = -1.0;
	for (const TPair<FString, FVector>& Hero : ServerHeroes)
	{
		const double Square = FVector::DistSquared2D(Pos, Hero.Value);
		Best = (Best < 0.0) ? Square : FMath::Min(Best, Square);
	}
	return Best < 0.0 ? 1.e9f : static_cast<float>(FMath::Sqrt(Best));
}

bool UBSAIPlayerSubsystem::GiveBodyPlayerState(const FBSAIPlayer& P, ABSAIPlayerController* Controller)
{
	// The game mode's player state (ABSPlayerState): the engine makes it for the controller, then the pawn takes it
	// when the controller possesses it. (Each body has a new controller; one that has a state already keeps it.)
	if (!Controller->PlayerState)
	{
		Controller->InitPlayerState();
	}
	ABSPlayerState* State = Controller->GetPlayerState<ABSPlayerState>();
	if (!State)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("AI players (server): no player state of the game's kind for %s, so no client would know who he is: no body for him"), *P.Entry.Identity.Name);
		if (Controller->PlayerState)
		{
			Controller->CleanupPlayerState();
		}
		return false;
	}
	State->SetIsABot(true);
	State->SetHero(P.Entry.Identity);
	return true;
}

void UBSAIPlayerSubsystem::TakeBodyPlayerState(ABSAIPlayerController* Controller)
{
	if (bServerCrowd && Controller && Controller->PlayerState)
	{
		// Before the controller goes: a controller that goes with a player state is logged out as a player who left.
		Controller->CleanupPlayerState();
	}
}

void UBSAIPlayerSubsystem::WriteServerLine()
{
	const UWorld* World = GetWorld();
	int32 Online = 0;
	int32 Bodies = 0;
	int32 Full = 0;
	// What is shut on a server (PartRunsHere) must not run there: one who sits is a gate that leaks, and one who rides or
	// glides while that is shut. And what the clients are sent of each body's mount and wing must be what its own parts
	// say, read from the very fields that are sent (TellRiders, TellGliders).
	TArray<FString> Leaks;
	TArray<FString> Untold;
	int32 Riders = 0;
	int32 RidersTold = 0;
	int32 Gliders = 0;
	int32 GlidersTold = 0;
	for (const FBSAIPlayer& P : Players)
	{
		Online += P.bOnline ? 1 : 0;
		if (!P.bOnline)
		{
			continue;
		}
		if (P.Hero.IsValid())
		{
			++Bodies;
			Full += (P.Level == EBSAISimLevel::Full) ? 1 : 0;
			const UBSMountComponent* Mount = P.Hero->GetMountComponent();
			const FName Rides = (Mount && Mount->HasMount()) ? Mount->GetSpec().Id : FName();
			const bool bOff = Mount && Mount->GetState() == EBSMountState::GettingOff;
			const UBSNetHeroComponent* Net = P.Hero->FindComponentByClass<UBSNetHeroComponent>();
			bool bSentOff = false;
			const FName Sent = Net ? Net->GetSentMount(bSentOff) : FName();
			Riders += Rides.IsNone() ? 0 : 1;
			RidersTold += (!Rides.IsNone() && Sent == Rides && bSentOff == bOff) ? 1 : 0;
			if (Sent != Rides || bSentOff != bOff)
			{
				Untold.Add(FString::Printf(TEXT("%s (on %s%s, the clients have %s%s)"), *P.Entry.Identity.Name, *Rides.ToString(), bOff ? TEXT(" getting off") : TEXT(""),
					*Sent.ToString(), bSentOff ? TEXT(" getting off") : TEXT("")));
			}
			const UBSGlideComponent* Glide = P.Hero->GetGlideComponent();
			const bool bGlides = Glide && Glide->IsGliding();
			const bool bSentGlides = Net && Net->IsGlidingOnServer();
			Gliders += bGlides ? 1 : 0;
			GlidersTold += (bGlides && bSentGlides) ? 1 : 0;
			if (bGlides != bSentGlides)
			{
				Untold.Add(FString::Printf(TEXT("%s (%s, the clients have that he %s)"), *P.Entry.Identity.Name, bGlides ? TEXT("glides") : TEXT("does not glide"), bSentGlides ? TEXT("does") : TEXT("does not")));
			}
		}
		// (While riding is shut nobody has a mount, with a body or without one.)
		const UBSMountComponent* HisMount = P.Hero.IsValid() ? P.Hero->GetMountComponent() : nullptr;
		if (!Settings->bRideOnServer && (P.bMounted || !P.MountId.IsNone() || (HisMount && HisMount->HasMount())))
		{
			Leaks.Add(P.Entry.Identity.Name + TEXT(" rides"));
		}
		const ABSAIPlayerController* Controller = P.Controller.Get();
		const bool bSits = !PartRunsHere(EBSAIOnlinePart::Sit, false)
			&& (P.Pose == EBSAIPose::Sitting || (Controller && (Controller->IsSeated() || Controller->Pose == EBSAIPose::Sitting)));
		const bool bFlies = !Settings->bGlideOnServer && (P.bGliding || (Controller && Controller->IsFlying()));
		if (bFlies || bSits)
		{
			Leaks.Add(FString::Printf(TEXT("%s%s%s"), *P.Entry.Identity.Name, bFlies ? TEXT(" glides") : TEXT(""), bSits ? TEXT(" sits") : TEXT("")));
		}
	}
	// Each body with a bot state of its own in the game's list, which has that body; and no bot state without a body.
	int32 States = 0;
	TSet<const APlayerState*> BotStates;
	TArray<FString> Unmatched;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	for (int32 Index = 0; GameState && Index < GameState->PlayerArray.Num(); ++Index)
	{
		const APlayerState* State = GameState->PlayerArray[Index];
		if (State && State->IsABot())
		{
			++States;
			BotStates.Add(State);
		}
	}
	TSet<const APlayerState*> Matched;
	for (const FBSAIPlayer& P : Players)
	{
		const ACharacter* Body = P.Hero.Get();
		if (!P.bOnline || !Body)
		{
			continue;
		}
		const APlayerState* State = Body->GetPlayerState();
		if (!State || !BotStates.Contains(State) || State->GetPawn() != Body || Matched.Contains(State))
		{
			Unmatched.Add(FString::Printf(TEXT("%s's body"), *P.Entry.Identity.Name));
			continue;
		}
		Matched.Add(State);
	}
	for (const APlayerState* State : BotStates)
	{
		if (!Matched.Contains(State))
		{
			Unmatched.Add(FString::Printf(TEXT("a bot state (%s) with no body of the crowd"), *State->GetPlayerName()));
		}
	}
	if (States != Bodies)
	{
		Unmatched.Add(FString::Printf(TEXT("%d bot player states in the game's list for %d bodies"), States, Bodies));
	}
	if (Unmatched.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("AI players (server): %d bodies, %d bot player states; not each body with its own: %s"), Bodies, States, *FString::Join(Unmatched, TEXT(", ")));
	}
	if (Leaks.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("AI players (server): %d do what is shut on a server: %s"), Leaks.Num(), *FString::Join(Leaks, TEXT(", ")));
	}
	// For each hero: how many bodies stand within 60 m, and the four nearest with their level and height (a client's
	// BSAINetSee names the same people; what they wear is each client's own work, as a server has no worn part).
	FString Near;
	for (const TPair<FString, FVector>& Hero : ServerHeroes)
	{
		TArray<TPair<float, const FBSAIPlayer*>> Around;
		for (const FBSAIPlayer& P : Players)
		{
			const ACharacter* Body = P.Hero.Get();
			const float Distance = Body ? static_cast<float>(FVector::Dist2D(Body->GetActorLocation(), Hero.Value)) : 1.e9f;
			if (P.bOnline && Distance < 6000.f)
			{
				Around.Emplace(Distance, &P);
			}
		}
		Around.Sort([](const TPair<float, const FBSAIPlayer*>& A, const TPair<float, const FBSAIPlayer*>& B) { return A.Key < B.Key; });
		FString Nearest;
		for (int32 Index = 0; Index < FMath::Min(Around.Num(), 4); ++Index)
		{
			const FBSAIPlayer& P = *Around[Index].Value;
			Nearest += FString::Printf(TEXT("%s%s(level %d, height %.3f)"), Nearest.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, P.Entry.Identity.Level, P.Height);
		}
		Near += FString::Printf(TEXT("; %s: %d within 60 m, nearest %s"), *Hero.Key, Around.Num(), Nearest.IsEmpty() ? TEXT("none") : *Nearest);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server): %d online, %d bodies (%d full), %d bot player states, %d heroes; the crowd's own tick over %d ticks: mean %.2f ms, worst %.2f ms (levels %.2f, thinking %.2f, moving %.2f, social %.2f ms); shut parts asked for: ride %d, glide %d, sit %d, emotes %d, chat %d, party fight %d%s"),
		Online, Bodies, Full, States, ServerHeroes.Num(), LineTicks, LineTicks > 0 ? LineTickSumMs / LineTicks : 0.0, LineTickWorstMs,
		LineTickWorstPartsMs[0], LineTickWorstPartsMs[1], LineTickWorstPartsMs[2], LineTickWorstPartsMs[3],
		ShutAsked[0], ShutAsked[1], ShutAsked[2], ShutAsked[3], ShutAsked[4], ShutAsked[5], *Near);
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) riding: %d ride with a body, %d of them the clients are told of; since the start the clients were told %d times that one got on and %d times that one got off (a body taken away as it rides is in the first only)"),
		Riders, RidersTold, ToldOn, ToldOff);
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) gliding: %d glide with a body, %d of them the clients are told of; since the start the clients were told %d times that one opened the wing and %d times that it closed"),
		Gliders, GlidersTold, ToldWingOn, ToldWingOff);
	if (Untold.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("AI players (server): %d whose riding or gliding no client was told rightly: %s"), Untold.Num(), *FString::Join(Untold, TEXT(", ")));
	}
	// The thinking's long steps and the ways spread over frames since the start (fx-next-10dec).
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) thinking: since the start %d thinking steps over 50 ms and %d ticks of the crowd over 20 ms; the ways spread over frames %s: %s"),
		LongThinkSteps, LongTicks, SpreadsWays() ? TEXT("on") : TEXT("off"), *WaySearchSummary());
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) world ticks: since the start %s"), *WorldTickSummary());
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) emotes: %s"), *ServerEmoteSummary());
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) seats: %s"), *ServerSeatSummary());
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (server) parties: %s"), *ServerPartySummary());
	LineTickSumMs = 0.0;
	LineTickWorstMs = 0.0;
	for (double& Part : LineTickWorstPartsMs)
	{
		Part = 0.0;
	}
	LineTicks = 0;
}

// ------------------------------------------------------------------------------------------------ a joined client

const FBSAIRosterEntry* UBSAIPlayerSubsystem::FindRosterEntry(const FString& Name)
{
	const double Seconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!bClientRosterRead && Seconds >= ClientRosterRetryAt)
	{
		bClientRosterRead = true;
		ClientRoster.Roster.Reset();
		ClientRosterByName.Reset();
		ClientRosterTwice.Reset();
		FString Error;
		const UBSAIPlayerSettings* Read = UBSAIPlayerSettings::Get();
		if (BSAIPlayerDataIO::LoadRoster(BSAIPlayerDataIO::DataPath(Read->RosterFile), ClientRoster, Error))
		{
			for (int32 Index = 0; Index < ClientRoster.Roster.Num(); ++Index)
			{
				const FString& Each = ClientRoster.Roster[Index].Identity.Name;
				if (ClientRosterByName.Contains(Each) || ClientRosterTwice.Contains(Each))
				{
					// Two of one name: a body of that name could be either, so neither dresses one.
					if (!ClientRosterTwice.Contains(Each))
					{
						UE_LOG(LogBrokenSky, Error, TEXT("AI players: the roster names %s twice; no body of that name is dressed"), *Each);
					}
					ClientRosterTwice.Add(Each);
					ClientRosterByName.Remove(Each);
					continue;
				}
				ClientRosterByName.Add(Each, Index);
			}
		}
		else
		{
			bClientRosterRead = false;
			ClientRosterRetryAt = Seconds + 10.0;
			UE_LOG(LogBrokenSky, Warning, TEXT("AI players (this client): no roster (%s); the server's AI players wait for their height and colours, and it is read again in 10 s"), *Error);
		}
	}
	const int32* Index = ClientRosterByName.Find(Name);
	return Index ? &ClientRoster.Roster[*Index] : nullptr;
}

bool UBSAIPlayerSubsystem::ClientDressNow(const ACharacter* Hero, FBSAIClientDress& Out) const
{
	// A bot's body whose own player state is the listed bot (not a body passed on to another state), with the server's
	// whole word on him on the body (UBSNetHeroComponent::TickIdentity puts it there, with its serial).
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	const ABSPlayerState* Bot = Hero ? Hero->GetPlayerState<ABSPlayerState>() : nullptr;
	if (!Body || !Bot || !Bot->IsABot() || Bot->GetPawn() != Hero || !Bot->HasHero())
	{
		return false;
	}
	const FBSHeroIdentity& Who = Body->GetIdentity();
	const FBSHeroIdentity& Said = Bot->GetHero();
	if (Who.Name.IsEmpty() || Who.Name != Said.Name || Who.Level != Said.Level || Who.Guild != Said.Guild || Who.ClassId != Said.ClassId
		|| Who.RaceId != Said.RaceId || Who.bFemale != Said.bFemale)
	{
		return false;   // the server's word is not on his body yet (TickIdentity puts it there on its next tick)
	}
	const USkeletalMeshComponent* Mesh = Hero->GetMesh();
	Out.Mesh = Mesh;
	Out.Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	Out.Worn = Hero->FindComponentByClass<UBSWornComponent>();
	Out.State = Bot;
	Out.Serial = Bot->GetHeroSerial();
	return true;
}

bool UBSAIPlayerSubsystem::IsClientDressed(const ACharacter* Hero) const
{
	FBSAIClientDress Current;
	const FBSAIClientDress* Done = ClientDressed.Find(Hero);
	return Done && ClientDressNow(Hero, Current) && *Done == Current;
}

void UBSAIPlayerSubsystem::TickJoinedClient(float DeltaTime)
{
#if !BS_PUBLIC_BUILD
	TickRideWords();   // (a test's: BSAIPlayerRideOnline.cpp)
#endif
	ClientLookLeft -= DeltaTime;
	if (ClientLookLeft > 0.f)
	{
		return;
	}
	ClientLookLeft = 0.25f;
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return;
	}
	for (int32 Index = 0; Index < GameState->PlayerArray.Num(); ++Index)
	{
		const APlayerState* State = GameState->PlayerArray[Index];
		ACharacter* Hero = (State && State->IsABot()) ? State->GetPawn<ACharacter>() : nullptr;
		FBSAIClientDress Current;
		if (!Hero || !ClientDressNow(Hero, Current) || Current.State.Get() != State)
		{
			continue;   // not his own state's row (a stale row that still names his body): his own row dresses him
		}
		// Once, and again for another mesh part, mesh, worn part or player state, or a new word on him.
		const FBSAIClientDress* Done = ClientDressed.Find(Hero);
		if (Done && *Done == Current)
		{
			continue;
		}
		if (DressServerBody(*Hero, Cast<IBSHeroPawn>(Hero)->GetIdentity()))
		{
			ClientDressed.Add(Hero, Current);
		}
	}
	for (auto It = ClientDressed.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

bool UBSAIPlayerSubsystem::DressServerBody(ACharacter& Hero, const FBSHeroIdentity& Who)
{
	// Not before his body has its mesh and its worn part (and a mesh on it): a later pass dresses him then.
	USkeletalMeshComponent* Mesh = Hero.GetMesh();
	UBSWornComponent* Worn = Hero.FindComponentByClass<UBSWornComponent>();
	if (!Mesh || !Mesh->GetSkeletalMeshAsset() || !Worn)
	{
		return false;
	}
	// One of the crowd: a bot whose name is in the crowd's roster (only the crowd makes bots: GiveBodyPlayerState). Not
	// before the roster is read (a read that failed is tried again): his height and colours come from it.
	const FBSAIRosterEntry* Entry = FindRosterEntry(Who.Name);
	if (!bClientRosterRead)
	{
		return false;
	}
	if (!Entry)
	{
		if (!ClientNotCrowd.Contains(Who.Name))
		{
			ClientNotCrowd.Add(Who.Name);
			UE_LOG(LogBrokenSky, Warning, TEXT("AI players (this client): %s is a bot the server sent, but not in the crowd's roster: left as he is"), *Who.Name);
		}
		return false;
	}
	// The worn gear's word for an AI player's body: the crowd's rows dress him, not a bag (none of his machines gives a
	// bot a bag: UBSNetBagComponent::BindServer gives one only to a hero a player controls).
	Hero.Tags.AddUnique(OnlineBodyTag);
	// As the server's controller set him up there: he blocks no hero here either, and costs what a body in the crowd costs.
	ABSAIPlayerController::PrepareBody(Hero);
	float Height = 1.f;
	if (Settings->bVariedCrowd)
	{
		Height = HeightFor(*Entry);
		DressMesh(Mesh, *Entry, Height);
		NoteDressedInSaddle(Hero, Height);   // (one who rides already: his height again when he is on his feet)
	}
	if (UBSWornSettings::Get()->bDressCrowd)
	{
		Worn->DressAsCrowd();
	}
	Worn->ArmAsCrowd();
	if (UBSEmoteComponent* Emote = Hero.FindComponentByClass<UBSEmoteComponent>())
	{
		// Every second AI player dances the other dance, the same ones as in single player (his id is his row's number).
		const int32 Row = static_cast<int32>(Entry - ClientRoster.Roster.GetData());
		Emote->SetClipFor(TEXT("dance"), (Row % 2) != 0 ? FName(TEXT("Dance2")) : FName());
	}
	++ClientBodiesDressed;
	FString Words;
	WornCount(&Hero, &Words);
	UE_LOG(LogBrokenSky, Display, TEXT("AI players (this client): %s, the server's, dressed as the crowd dresses him: %s %s %s, level %d, height %.3f, wears %s%s"),
		*Who.Name, *Who.RaceId.ToString(), Who.bFemale ? TEXT("woman") : TEXT("man"), *Who.ClassId.ToString(), Who.Level, Height,
		Words.IsEmpty() ? TEXT("nothing of the crowd's") : *Words, TEXT(""));
	return true;
}

// ------------------------------------------------------------------------------------------------ the test word

void UBSAIPlayerSubsystem::CommandNetSee(const TArray<FString>& Args, UWorld* World)
{
	UBSAIPlayerSubsystem* Self = Get(World);
	if (!Self || Args.Num() < 1)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSee: want <tag> [near=<m>] [bodies_over=<n>] [server=all] [named=all] [dressed=all] [tall=all] [wearing=all] [moved_over=<n>] [since=<tag> kept=<n> kept_over=<n> kept_near_over=<n> new_over=<n> again_over=<n>]"));
		return;
	}
	const FString Tag = Args[0];
	TMap<FString, FString> Want;
	for (int32 Index = 1; Index < Args.Num(); ++Index)
	{
		FString Key;
		FString Value;
		if (Args[Index].Split(TEXT("="), &Key, &Value))
		{
			Want.Add(Key, Value);
		}
	}
	const float Near = Want.Contains(TEXT("near")) ? FCString::Atof(*Want[TEXT("near")]) * 100.f : 6000.f;
	const TCHAR* Machine = FBSNet::IsJoinedClient(World) ? TEXT("client") : FBSNet::IsDedicatedServer(World) ? TEXT("server") : TEXT("single");
	const APlayerController* Own = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Eye = Own ? Own->GetPawn() : nullptr;
	if (!Eye)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSee %s %s: NO, this machine has no hero of its own to look from"), *Tag, Machine);
		return;
	}
	const bool bClient = FBSNet::IsJoinedClient(World);
	const float MeshScale = UBSGameSettings::Get()->HeroMeshScale;
	int32 Bodies = 0;
	int32 FromServer = 0;
	int32 Named = 0;
	int32 Dressed = 0;
	int32 Tall = 0;
	int32 Wearing = 0;
	int32 Moved = 0;
	TArray<TPair<float, FString>> Seen;
	TArray<TWeakObjectPtr<const ACharacter>> Here;
	TSet<FString> NamesHere;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		ACharacter* Hero = *It;
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		if (!Body || Hero == Eye)
		{
			continue;
		}
		const APlayerState* State = Hero->GetPlayerState();
		const bool bBot = State && State->IsABot();
		if (!bBot && !Hero->ActorHasTag(OnlineBodyTag))
		{
			continue;   // a player's hero, a person of the zone
		}
		const float Distance = static_cast<float>(FVector::Dist2D(Hero->GetActorLocation(), Eye->GetActorLocation()));
		if (Distance > Near)
		{
			continue;
		}
		++Bodies;
		FromServer += bBot ? 1 : 0;
		const FBSHeroIdentity& Who = Body->GetIdentity();
		const FBSAIRosterEntry* Entry = Self->FindRosterEntry(Who.Name);
		Named += Entry ? 1 : 0;
		// Dressed here: by this client's pass (a joined client), or by the crowd that made him (single player, a server).
		const bool bDressed = bClient ? Self->IsClientDressed(Hero) : Hero->ActorHasTag(OnlineBodyTag);
		Dressed += bDressed ? 1 : 0;
		const USkeletalMeshComponent* Mesh = Hero->GetMesh();
		const float WantScale = MeshScale * (Entry && Self->Settings->bVariedCrowd ? Self->HeightFor(*Entry) : 1.f);
		const bool bTall = Mesh && FMath::Abs(Mesh->GetRelativeScale3D().Z - WantScale) < 0.002f;
		Tall += bTall ? 1 : 0;
		FString Words;
		Wearing += WornCount(Hero, &Words) > 0 ? 1 : 0;
		// Moved: the same body (not another of that name, sent anew) more than a metre from where the last line had it.
		const FVector Pos = Hero->GetActorLocation();
		if (const FVector* Was = Self->NetSeeLastPos.Find(Hero))
		{
			Moved += FVector::Dist2D(*Was, Pos) > 100.0 ? 1 : 0;
		}
		Self->NetSeeLastPos.Add(Hero, Pos);
		Here.Add(Hero);
		NamesHere.Add(Who.Name);
		const float Shown = Mesh && MeshScale > 0.f ? static_cast<float>(Mesh->GetRelativeScale3D().Z) / MeshScale : 0.f;
		Seen.Emplace(Distance, FString::Printf(TEXT("%s(level %d, height %.3f%s%s: %s)"), *Who.Name, Who.Level, Shown, bTall ? TEXT("") : TEXT(" NOT his height"),
			Entry ? TEXT("") : TEXT(", not in the roster"), Words.IsEmpty() ? TEXT("wears nothing") : *Words));
	}
	// Against an earlier line (since=<tag>): how many of the bodies it saw this machine still has, anywhere (a body the
	// server stops sending, when his hero went far away, is gone from it) and within this line's reach (the same bodies
	// still around the hero), and how many here are new since then (sent anew).
	int32 Kept = -1;
	int32 KeptNear = -1;
	int32 New = -1;
	int32 Again = -1;
	bool bSinceMissing = false;
	if (const FString* Since = Want.Find(TEXT("since")))
	{
		Kept = 0;
		KeptNear = 0;
		New = 0;
		const TArray<TWeakObjectPtr<const ACharacter>>* Then = Self->NetSeeSeen.Find(*Since);
		bSinceMissing = (Then == nullptr);
		for (int32 Index = 0; Then && Index < Then->Num(); ++Index)
		{
			Kept += (*Then)[Index].IsValid() ? 1 : 0;
			KeptNear += ((*Then)[Index].IsValid() && Here.Contains((*Then)[Index])) ? 1 : 0;
		}
		for (const TWeakObjectPtr<const ACharacter>& Body : Here)
		{
			New += (Then && Then->Contains(Body)) ? 0 : 1;
		}
		// Again: AI players of that line here again, by name (the same people, whether the same bodies or bodies sent anew).
		Again = 0;
		const TSet<FString>* NamesThen = Self->NetSeeNames.Find(*Since);
		for (const FString& Name : NamesHere)
		{
			Again += (NamesThen && NamesThen->Contains(Name)) ? 1 : 0;
		}
	}
	for (auto It = Self->NetSeeLastPos.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	Self->NetSeeSeen.Add(Tag, Here);
	Self->NetSeeNames.Add(Tag, NamesHere);
	Seen.Sort([](const TPair<float, FString>& A, const TPair<float, FString>& B) { return A.Key < B.Key; });
	FString Names;
	for (int32 Index = 0; Index < Seen.Num(); ++Index)
	{
		Names += (Index > 0 ? TEXT(", ") : TEXT("")) + Seen[Index].Value;
	}

	TArray<FString> Faults;
	auto Over = [&Want, &Faults](const TCHAR* Key, int32 Have)
	{
		if (const FString* Value = Want.Find(Key))
		{
			const int32 Least = FCString::Atoi(**Value);
			if (Have <= Least)
			{
				Faults.Add(FString::Printf(TEXT("%s: %d, wanted over %d"), Key, Have, Least));
			}
		}
	};
	auto All = [&Want, &Faults, Bodies](const TCHAR* Key, int32 Have)
	{
		if (Want.Contains(Key) && Have != Bodies)
		{
			Faults.Add(FString::Printf(TEXT("%s: %d of %d"), Key, Have, Bodies));
		}
	};
	Over(TEXT("bodies_over"), Bodies);
	Over(TEXT("moved_over"), Moved);
	Over(TEXT("new_over"), New);
	Over(TEXT("again_over"), Again);
	Over(TEXT("kept_over"), Kept);
	Over(TEXT("kept_near_over"), KeptNear);
	if (const FString* Since = Want.Find(TEXT("since")))
	{
		if (bSinceMissing)
		{
			Faults.Add(FString::Printf(TEXT("since: there was no line %s before this one"), **Since));
		}
	}
	All(TEXT("server"), FromServer);
	All(TEXT("named"), Named);
	All(TEXT("dressed"), Dressed);
	All(TEXT("tall"), Tall);
	All(TEXT("wearing"), Wearing);
	if (const FString* Value = Want.Find(TEXT("kept")))
	{
		if (Kept != FCString::Atoi(**Value))
		{
			Faults.Add(FString::Printf(TEXT("kept: %d, wanted %s"), Kept, **Value));
		}
	}

	const FString Against = Kept < 0 ? FString() : FString::Printf(TEXT(" since=%s kept=%d kept_near=%d new=%d again=%d"), *Want[TEXT("since")], Kept, KeptNear, New, Again);
	const FString Line = FString::Printf(TEXT("BSAINetSee %s %s within %.0f m: bodies=%d server=%d named=%d dressed=%d tall=%d wearing=%d moved=%d%s [%s]"),
		*Tag, Machine, Near / 100.f, Bodies, FromServer, Named, Dressed, Tall, Wearing, Moved, *Against, *Names);
	if (Faults.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s NO: %s"), *Line, *FString::Join(Faults, TEXT("; ")));
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s yes"), *Line);
	}
}

namespace
{
#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	FAutoConsoleCommandWithWorldAndArgs GBSAINetSee(TEXT("BSAINetSee"),
		TEXT("BSAINetSee <tag> [near=<m>] [bodies_over=<n>] [server=all] [named=all] [dressed=all] [tall=all] [wearing=all] [moved_over=<n>] [since=<tag> kept=<n> kept_over=<n> new_over=<n> again_over=<n>]: this machine's line about the AI bodies near its hero (online: the server's), with its checks."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&UBSAIPlayerSubsystem::CommandNetSee));
#endif
}
