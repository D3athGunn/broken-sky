#include "BSNetLoadBot.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "BrokenSky.h"
#include "BSChatSubsystem.h"
#include "BSChatTypes.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroPawn.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSNet.h"
#include "BSNetLoadGround.h"
#include "BSNetPlayerComponent.h"
#include "BSPartySubsystem.h"
#include "BSPlayerState.h"

namespace
{
	/** How often it looks about and decides, a second: a player's eye, not a machine's. */
	const double ThinkEvery = 0.25;
	/** How far it sees something to fight, and how far over its own level that may be. */
	const float LookCm = 2500.f;
	const int32 LevelsOver = 1;
	/** A place of its way counts as reached this near; the last one this near. */
	const double PassCm = 120.0;
	const double ArriveCm = 160.0;
	/** A trader's window opens this near to him (the server's reach is UBSNetSettings::PersonReach, 10 m). */
	const double TraderCm = 600.0;
	/** A camp with nothing to fight is left after this long. */
	const double CampWaitSeconds = 25.0;

	float YawOf(const FVector2D& Way)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)));
	}

	const TCHAR* DoWord(int32 Do, bool bFights)
	{
		if (bFights)
		{
			return TEXT("fights");
		}
		switch (Do)
		{
		case 0: return TEXT("chooses");
		case 1: return TEXT("walks");
		case 2: return TEXT("at_camp");
		case 3: return TEXT("trades");
		default: return TEXT("dead");
		}
	}
}

void UBSNetLoadBot::Setup(int32 InNumber, const FString& InHeroLine, const FString& InPlay, UBSNetLoadGround* InGround, const TArray<FString>& InLines)
{
	Number = InNumber;
	HeroLine = InHeroLine;
	Play = InPlay;
	Ground = InGround;
	Lines = InLines;
	const FString Words = Play.ToLower();
	const bool bAll = Words.IsEmpty() || Words.Contains(TEXT("all"));
	bWalk = bAll || Words.Contains(TEXT("walk"));
	bFight = bAll || Words.Contains(TEXT("fight"));
	bTrade = bAll || Words.Contains(TEXT("trade"));
	bChat = bAll || Words.Contains(TEXT("chat"));
	Random.Initialize(7919 * Number + 13);
	KillsATrip = 2 + Number % 3;
}

void UBSNetLoadBot::SetStand(const FString& At, int32 Level, const FString& When)
{
	Stand = At.Equals(TEXT("crowd"), ESearchCase::IgnoreCase) ? EStand::Crowd : At.Equals(TEXT("spread"), ESearchCase::IgnoreCase) ? EStand::Spread : EStand::Start;
	MadeLevel = FMath::Clamp(Level, 0, 60);
	StandWhen = When;
}

ACharacter* UBSNetLoadBot::Body(const UWorld* World) const
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return Controller ? Controller->GetCharacter() : nullptr;
}

bool UBSNetLoadBot::HasWalk() const
{
	return Ground && Ground->GetWalk().IsThere();
}

void UBSNetLoadBot::AfterPackets(UWorld* World)
{
	if (bHeroTaken)
	{
		return;
	}
	UBSNetPlayerComponent* Mine = UBSNetPlayerComponent::Local(World);
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Mine || !Controller)
	{
		return;
	}
	Mine->LeaveHeroToBot();   // (else the game's default hero could be asked for in between, and taken)
	if (const ABSPlayerState* State = Controller->GetPlayerState<ABSPlayerState>())
	{
		if (State->HasHero())
		{
			bHeroTaken = true;
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d plays %s (the server took its hero after %d asks)"), Number, *State->GetHero().Name, HeroAsks);
			return;
		}
	}
	// As the game's client says it (-BSHero), and before that client's own component does: this program has many
	// clients and one command line, so the switch cannot name each one's hero. Said again if the server has not
	// taken it in two seconds (it asks to hear it again when the player's state was not there yet).
	const double Now = FPlatformTime::Seconds();
	if (HeroAsks >= 8 || Now - HeroAskedAt < 2.0)
	{
		return;
	}
	TArray<FString> Parts;
	HeroLine.ParseIntoArray(Parts, TEXT(","), false);
	if (Parts.Num() < 4)
	{
		return;
	}
	const FString Sex = Parts[2].TrimStartAndEnd();
	const bool bFemale = Sex.StartsWith(TEXT("f"), ESearchCase::IgnoreCase) || Sex.StartsWith(TEXT("w"), ESearchCase::IgnoreCase);
	HeroAskedAt = Now;
	++HeroAsks;
	// No start pieces: the server gives him his class's own start armour, as it does a player who chose none (the
	// armour swap of 8 Dec added the choice; a light client has no New Hero window).
	Mine->ServerSetHero(Parts[0].TrimStartAndEnd(), FBSNetName(FName(*Parts[1].TrimStartAndEnd().ToLower())), FBSNetName(FName(*Parts[3].TrimStartAndEnd().ToLower())), bFemale,
		TArray<FBSNetName>());
}

// ---------------------------------------------------------------------------------------------------------------
// Each frame.

void UBSNetLoadBot::Steer(UWorld* World, float DeltaSeconds)
{
	ACharacter* Hero = Body(World);
	if (!Hero || !bHeroTaken)
	{
		return;
	}
	IBSHeroPawn* HeroBody = Cast<IBSHeroPawn>(Hero);
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const double Now = World->GetTimeSeconds();
	const FVector At = Hero->GetActorLocation();
	if (!bHomeSet)
	{
		bHomeSet = true;
		Home = FVector2D(At);
		LastPlace = At;
		// (Each client begins a little after the one before, and says its first line at a time of its own.)
		NextThinkAt = Now + 2.0 + 0.4 * (Number % 10);
		NextSayAt = Now + 25.0 + Random.FRandRange(0.f, 100.f);
		ProgressAt = Now;
		ProgressFrom = Home;
		LastTradeAt = Now;
	}
	// What he walked. A step his speed does not explain is the server's: it put him where it has him.
	const double Moved = FVector::Dist2D(At, LastPlace);
	const float Top = HeroBody ? HeroBody->GetTopSpeed() : 600.f;
	if (Moved > Top * DeltaSeconds * 2.0 + 60.0)
	{
		++Jumps;
	}
	else
	{
		Walked += Moved;
	}
	LastPlace = At;
	if (!Player || !HeroBody || !(bWalk || bFight || bTrade || bChat))
	{
		return;
	}
	if (Now >= NextThinkAt)
	{
		NextThinkAt = Now + ThinkEvery;
		Think(World, *Combat, *Player, Hero, Now);
	}
	Move(World, *Combat, *Player, Hero, *HeroBody, Now);
}

int32 UBSNetLoadBot::CountInBag(UWorld* World, FName ItemId)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(World);
	const UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	int32 Count = 0;
	if (Bag)
	{
		for (const FBSBagSlot& Slot : Bag->ReadSlots())
		{
			Count += Slot.ItemId == ItemId ? Slot.Count : 0;
		}
	}
	return Count;
}

void UBSNetLoadBot::ForgetWorld()
{
	// A new world (the client joined again, or lost its server): what it knew of the last one is gone. Its hero is asked
	// for again, and it chooses where to go from where it stands.
	HeroAsks = 0;
	HeroAskedAt = -1.0e9;
	bHeroTaken = false;
	bHomeSet = false;
	Do = EDo::Begin;
	Aim = EAim::None;
	Path.Reset();
	PathAt = 0;
	Foe = nullptr;
	Avoid = nullptr;
	EdgeSince = 0.0;
	EatItem = NAME_None;
	WaitUntil = 0.0;
	NextThinkAt = 0.0;
	StuckOnWay = 0;
	bMade = false;
	bStands = false;
}

// ---------------------------------------------------------------------------------------------------------------
// Where the test puts it.

void UBSNetLoadBot::TakeStand(UWorld* World, const UBSCombatComponent& Player, const ACharacter* Hero, double Now)
{
	// (Asked of the server by the tests' own words: a server without -BSNetTests hears none, and he walks from its start.)
	if (!bRoutesRead)
	{
		ReadRoutes(Player);
	}
	UBSNetPlayerComponent* Mine = UBSNetPlayerComponent::Local(World);
	if (!Mine)
	{
		WaitUntil = Now + 1.0;   // (his player's part is not here yet: asked again)
		return;
	}
	bStands = true;
	if (Camps.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: client %d has no camp to stand at: it stays where the server's start put it"), Number);
		return;
	}
	const FBSNetLoadRoute& Camp = Ground->Routes[Camps[CampAt]];
	if (!bMade)
	{
		bMade = true;
		const FString* CampLevel = Camp.More.Find(TEXT("level"));
		const int32 Level = FMath::Max(MadeLevel, Stand == EStand::Spread && CampLevel ? FCString::Atoi(**CampLevel) + 1 : 0);
		if (Level > 1)
		{
			Mine->ServerTest(TEXT("give"), FString::Printf(TEXT("made %d"), Level));
		}
	}
	// Round the camp's middle, each client at a turn and a distance of its own (the sunflower's turn: no two together).
	const double Turn = 2.39996 * Number;
	const double Away = Stand == EStand::Crowd ? 350.0 + 150.0 * FMath::Sqrt(static_cast<double>(Number)) : 600.0;
	FVector2D Place = Camp.Points[0] + Away * FVector2D(FMath::Cos(Turn), FMath::Sin(Turn));
	FString Height = TEXT("ground");
	FIntPoint Near;
	float Z = 0.f;
	if (HasWalk() && Ground->GetWalk().Nearest(Place, 1500.f, Ground->Blocked, Near))
	{
		Place = Ground->GetWalk().PlaceOf(Near);
		if (Ground->GetData().HeightAt(Place.X, Place.Y, Z))
		{
			Height = FString::Printf(TEXT("%.1f"), Z + Hero->GetSimpleCollisionHalfHeight() + 5.f);
		}
	}
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Camp.Points[0].Y - Place.Y, Camp.Points[0].X - Place.X));
	Mine->ServerTest(TEXT("place"), FString::Printf(TEXT("%.1f %.1f %s %.1f"), Place.X, Place.Y, *Height, Yaw));
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d takes its stand at the camp %s, %.0f,%.0f"), Number, *Camp.Id, Place.X, Place.Y);
	Do = EDo::Begin;
	Path.Reset();
	WaitUntil = Now + 2.0;
}

// ---------------------------------------------------------------------------------------------------------------
// Looking about and deciding.

void UBSNetLoadBot::Think(UWorld* World, UBSCombatSubsystem& Combat, UBSCombatComponent& Player, ACharacter* Hero, double Now)
{
	const FVector2D Here(Hero->GetActorLocation());

	// ---- Dead: the release, as a player clicks it, and again if the server has not stood him up.
	if (Player.IsDead())
	{
		if (Do != EDo::Dead)
		{
			Do = EDo::Dead;
			++Deaths;
			Path.Reset();
			Foe = nullptr;
			NextReleaseAt = Now + 4.0 + Random.FRandRange(0.f, 4.f);
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d: its hero died at %.0f,%.0f (death %d)"), Number, Here.X, Here.Y, Deaths);
		}
		else if (Now >= NextReleaseAt)
		{
			Combat.ReleasePlayer();
			NextReleaseAt = Now + 6.0;
		}
		return;
	}
	if (Do == EDo::Dead)
	{
		Do = EDo::Begin;
		WaitUntil = Now + 3.0;
		bStands = false;
	}
	if (Stand != EStand::Start && !bStands)
	{
		if (Now >= WaitUntil)
		{
			if (!StandWhen.IsEmpty() && !FPaths::FileExists(StandWhen))
			{
				WaitUntil = Now + 1.0;   // (not called yet: he stands where the server's start put him)
				return;
			}
			StandWhen.Reset();
			TakeStand(World, Player, Hero, Now);
		}
		return;
	}

	// ---- A line in Zone chat now and then.
	if (bChat && Lines.Num() > 0 && Now >= NextSayAt)
	{
		NextSayAt = Now + Random.FRandRange(70.f, 200.f);
		if (UBSChatSubsystem* Chat = UBSChatSubsystem::Get(World))
		{
			Chat->PostFromPlayer(EBSChatChannel::Zone, Lines[Random.RandRange(0, Lines.Num() - 1)]);
			++Said;
		}
	}

	// ---- Something to eat when hurt and nothing attacks: what it bought that heals. Eaten counts once the bag holds one
	// fewer of it (the server took the use); an ask the bag does not show within 3 s counts as refused.
	if (!EatItem.IsNone())
	{
		const int32 Left = CountInBag(World, EatItem);
		if (Left < EatCountBefore)
		{
			++Eaten;
			EatItem = NAME_None;
		}
		else if (Now - EatAskedAt > 3.0)
		{
			++EatNot;
			EatItem = NAME_None;
		}
	}
	if (bTrade && EatItem.IsNone() && !Foe.IsValid() && Now >= NextEatAt && Food.Num() > 0 && Player.GetMaxHealth() > 0.f && Player.GetHealth() < 0.6f * Player.GetMaxHealth() && !Player.IsInCombat())
	{
		NextEatAt = Now + 8.0;
		const UBSItemSubsystem* Items = UBSItemSubsystem::Get(World);
		UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
		const TArray<FBSBagSlot>* Slots = Bag ? &Bag->ReadSlots() : nullptr;
		for (int32 Slot = 0; Slots && Slot < Slots->Num(); ++Slot)
		{
			if ((*Slots)[Slot].Count > 0 && Food.Contains((*Slots)[Slot].ItemId))
			{
				EatItem = (*Slots)[Slot].ItemId;
				EatCountBefore = CountInBag(World, EatItem);
				EatAskedAt = Now;
				Bag->UseSlot(Slot);
				++EatAsks;
				break;
			}
		}
	}

	// ---- The fight: is it over, and is there a new one.
	if (UBSCombatComponent* Aimed = Foe.Get())
	{
		const bool bGone = Aimed->IsDead() || !Player.IsHostileTo(Aimed);
		const bool bLong = Now - FoeSince > 75.0 || FVector2D::Distance(Here, FVector2D(Aimed->GetUnitLocation())) > 6000.0;
		if (bGone || bLong)
		{
			if (Aimed->IsDead())
			{
				++Kills;
				++KillsThisTrip;
			}
			else
			{
				++LostFoes;
				Avoid = Aimed;
				AvoidUntil = Now + 40.0;
			}
			Foe = nullptr;
			Path.Reset();
			LastFightAt = Now;
			WaitUntil = Now + Random.FRandRange(0.5f, 2.0f);
			// (Where it was going when the fight began, it chooses again: the trader if that is still due, else its camp.)
			Do = (Do == EDo::Walk) ? EDo::Begin : Do;
		}
	}
	else if (!Foe.IsExplicitlyNull())
	{
		// (The one it fought is gone from this client: out of the server's sight of it, or dead and taken away.)
		Foe = nullptr;
		Path.Reset();
		LastFightAt = Now;
		Do = (Do == EDo::Walk) ? EDo::Begin : Do;
	}
	if (!Foe.IsValid() && bFight && Do != EDo::Trade)
	{
		LookForFoe(Combat, Player, Here, Now);
	}
	if (Foe.IsValid())
	{
		return;   // (the fight is steered each frame: Move)
	}

	// ---- Where to go.
	if (Now < WaitUntil)
	{
		return;
	}
	switch (Do)
	{
	case EDo::Begin:
		Plan(World, Player, Here, Now);
		break;
	case EDo::Walk:
		if (PathAt >= Path.Num())
		{
			Arrived(World, Here, Now);
		}
		break;
	case EDo::AtCamp:
		if (Now - FMath::Max(AtCampSince, LastFightAt) > CampWaitSeconds && Camps.Num() > 1)
		{
			// Nothing to fight here for a while: on to the next camp.
			CampAt = (CampAt + 1) % Camps.Num();
			Do = EDo::Begin;
		}
		else
		{
			Plan(World, Player, Here, Now);
		}
		break;
	case EDo::Trade:
		TradeStep(World, Here, Now);
		break;
	default:
		break;
	}
}

void UBSNetLoadBot::LookForFoe(UBSCombatSubsystem& Combat, UBSCombatComponent& Player, const FVector2D& Here, double Now)
{
	// On the way to a trader, and when badly hurt, only what attacks it; else whatever it may fight within its look.
	const bool bOnlyAtMe = (Do == EDo::Walk && Aim == EAim::Trader) || (Player.GetMaxHealth() > 0.f && Player.GetHealth() < 0.45f * Player.GetMaxHealth());
	TArray<UBSCombatComponent*> Near;
	Combat.GetHostilesNear(&Player, LookCm, Near);
	for (UBSCombatComponent* Each : Near)
	{
		if (!Each || Each->IsDead() || (Each == Avoid.Get() && Now < AvoidUntil))
		{
			continue;
		}
		const bool bAtMe = Each->GetTarget() == &Player;
		if (!bAtMe && (bOnlyAtMe || Each->GetLevel() > Player.GetLevel() + LevelsOver))
		{
			continue;
		}
		if (HasWalk())
		{
			// (Only on ground it can walk to: not one on a rock, or beyond what was read.)
			FIntPoint Ignored;
			if (!Ground->GetWalk().Nearest(FVector2D(Each->GetUnitLocation()), 250.f, Ground->Blocked, Ignored))
			{
				continue;
			}
		}
		Foe = Each;
		FoeSince = Now;
		NextFoeWayAt = 0.0;
		EdgeSince = 0.0;
		NextKeyAt = Now + Random.FRandRange(0.3f, 0.9f);
		++Fights;
		Path.Reset();
		// What it fights with: a skill that reaches far keeps it at that reach; else it goes up to him.
		WantGap = 120.f;
		for (int32 Slot = 1; Slot <= 10; ++Slot)
		{
			FBSSkillSpec Skill;
			if (Player.GetSkillInSlot(Slot, Skill) && Skill.Target == EBSSkillTarget::Enemy && Skill.Range >= 1000.f)
			{
				const EBSSkillResult Can = Player.CanUseSkill(Slot);
				if (Can != EBSSkillResult::NotLearned && Can != EBSSkillResult::NoSuchSkill && Can != EBSSkillResult::NotBuiltYet)
				{
					WantGap = FMath::Clamp(Skill.Range * 0.75f, 600.f, 1800.f);
					break;
				}
			}
		}
		// The click on him and the plain attack: the player's own unit asks the server for both.
		Player.SetTarget(Each);
		Player.SetAutoAttack(true);
		ProgressAt = Now;
		ProgressFrom = Here;
		StuckOnWay = 0;
		return;
	}
}

void UBSNetLoadBot::ReadRoutes(const UBSCombatComponent& Player)
{
	bRoutesRead = true;
	Camps.Reset();
	Traders.Reset();
	Roads.Reset();
	if (!Ground)
	{
		return;
	}
	if (Stand != EStand::Start)
	{
		// Its one camp: the routes' first with ground (all in one fight), or the one of its number (one near every camp).
		for (int32 Index = 0; Index < Ground->Routes.Num(); ++Index)
		{
			const FBSNetLoadRoute& Route = Ground->Routes[Index];
			FIntPoint Near;
			if (Route.What == TEXT("camp") && (!HasWalk() || Ground->GetWalk().Nearest(Route.Points[0], 1500.f, Ground->Blocked, Near)))
			{
				Camps.Add(Index);
			}
		}
		if (Camps.Num() > 0)
		{
			const int32 Mine = Camps[Stand == EStand::Crowd ? 0 : (Number - 1) % Camps.Num()];
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d: %d camps of the routes have ground; its own is %s"), Number, Camps.Num(), *Ground->Routes[Mine].Id);
			Camps.Reset();
			Camps.Add(Mine);
		}
		CampAt = 0;
		return;
	}
	TArray<int32> AnyCamp;
	for (int32 Index = 0; Index < Ground->Routes.Num(); ++Index)
	{
		const FBSNetLoadRoute& Route = Ground->Routes[Index];
		if (Route.bRoad)
		{
			// (A link is there for the ground's reading; a road is one a traveller walks.)
			if (!Route.Id.StartsWith(TEXT("link_")) && Route.Points.Num() >= 2)
			{
				Roads.Add(Index);
			}
		}
		else if (Route.What == TEXT("camp"))
		{
			AnyCamp.Add(Index);
			const FString* Level = Route.More.Find(TEXT("level"));
			if (!Level || FCString::Atoi(**Level) <= Player.GetLevel() + LevelsOver)
			{
				Camps.Add(Index);
			}
		}
		else if (Route.What == TEXT("trader"))
		{
			Traders.Add(Index);
		}
	}
	if (Camps.Num() == 0)
	{
		Camps = AnyCamp;
	}
	// The camps whose creatures leave something come first (a player hunts what pays), and the test's clients spread
	// over those: each begins at one of its own, and goes on round all the camps as they empty.
	int32 Paying = 0;
	if (bTrade)
	{
		Camps.StableSort([this](int32 A, int32 B)
		{
			const FString* DropsA = Ground->Routes[A].More.Find(TEXT("drops"));
			const FString* DropsB = Ground->Routes[B].More.Find(TEXT("drops"));
			return (DropsA && FCString::Atoi(**DropsA) > 0) && !(DropsB && FCString::Atoi(**DropsB) > 0);
		});
		for (int32 Index : Camps)
		{
			const FString* Drops = Ground->Routes[Index].More.Find(TEXT("drops"));
			Paying += (Drops && FCString::Atoi(**Drops) > 0) ? 1 : 0;
		}
	}
	const int32 Spread = Paying > 0 ? Paying : Camps.Num();
	CampAt = Spread > 0 ? (Number - 1) % Spread : 0;
}

bool UBSNetLoadBot::TradeIsDue(UWorld* World, double Now) const
{
	if (!bTrade || Traders.Num() == 0)
	{
		return false;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(World);
	const UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	if (!Bag)
	{
		return false;
	}
	// After its kills of this trip (or, with no fights, every few minutes), if it has something to sell or to pay with.
	const bool bTime = bFight ? KillsThisTrip >= KillsATrip : Now - LastTradeAt > 150.0;
	if (!bTime)
	{
		return false;
	}
	if (Bag->GetMoney() > 0)
	{
		return true;
	}
	for (const FBSBagSlot& Slot : Bag->ReadSlots())
	{
		if (Slot.Count > 0 && Items->GetSellPrice(Slot.ItemId) > 0)
		{
			return true;
		}
	}
	return false;
}

void UBSNetLoadBot::Plan(UWorld* World, const UBSCombatComponent& Player, const FVector2D& Here, double Now)
{
	if (!bRoutesRead)
	{
		ReadRoutes(Player);
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d begins at %.0f,%.0f, level %d: %d camps for it, %d traders, %d roads; its first camp is %s"),
			Number, Here.X, Here.Y, Player.GetLevel(), Camps.Num(), Traders.Num(), Roads.Num(), Camps.Num() > 0 ? *Ground->Routes[Camps[CampAt]].Id : TEXT("none"));
	}
	if (!bWalk)
	{
		return;   // it stands, and fights what comes
	}
	// ---- To a trader, when it is time.
	if (Do != EDo::AtCamp || !Foe.IsValid())
	{
		if (TradeIsDue(World, Now))
		{
			const UBSItemSubsystem* Items = UBSItemSubsystem::Get(World);
			int32 Best = INDEX_NONE;
			double BestFar = TNumericLimits<double>::Max();
			for (int32 Index : Traders)
			{
				const FBSNetLoadRoute& Route = Ground->Routes[Index];
				const double Far = FVector2D::Distance(Here, Route.Points[0]) * Random.FRandRange(0.8f, 1.25f);
				if (Items && Items->IsVendor(FName(*Route.Id)) && Far < BestFar)
				{
					BestFar = Far;
					Best = Index;
				}
			}
			if (Best != INDEX_NONE && GoTo(Here, Ground->Routes[Best].Points[0], EAim::Trader, Now))
			{
				TraderAt = Best;
				return;
			}
			// (No trader it can walk to: the kills count on, and it asks again after the next one.)
			KillsThisTrip = 0;
			LastTradeAt = Now;
		}
	}
	// ---- To its camp, or about on the camp's ground.
	if (bFight && Camps.Num() > 0)
	{
		const FBSNetLoadRoute& Camp = Ground->Routes[Camps[CampAt]];
		const double Far = FVector2D::Distance(Here, Camp.Points[0]);
		if (Do != EDo::AtCamp && Far > Camp.RadiusCm * 0.5)
		{
			if (!GoTo(Here, Camp.Points[0], EAim::Camp, Now))
			{
				// No way to this camp from here: on to the next one; a camp it finds no way to three times is not one of
				// this client's.
				const int32 Fails = ++CampFails.FindOrAdd(Camps[CampAt]);
				UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d finds no way to the camp %s from %.0f,%.0f (time %d)%s"), Number, *Camp.Id, Here.X, Here.Y, Fails,
					Fails >= 3 && Camps.Num() > 1 ? TEXT(": left out") : TEXT(""));
				if (Fails >= 3 && Camps.Num() > 1)
				{
					Camps.RemoveAt(CampAt);
					CampAt = CampAt % Camps.Num();
				}
				else
				{
					CampAt = (CampAt + 1) % Camps.Num();
				}
				WaitUntil = Now + 2.0;
			}
			return;
		}
		if (Do != EDo::AtCamp)
		{
			Do = EDo::AtCamp;
			AtCampSince = Now;
		}
		// About on the camp's ground: a place somewhere in it, and a look round on the way.
		const float Reach = FMath::Max(Camp.RadiusCm * 0.8f, 500.f);
		const FVector2D Place = Camp.Points[0] + FVector2D(Random.FRandRange(-Reach, Reach), Random.FRandRange(-Reach, Reach));
		if (!GoTo(Here, Place, EAim::About, Now))
		{
			WaitUntil = Now + 1.0;
		}
		return;
	}
	// ---- No camps (or no fights asked for): along a road and back, or about where it began.
	if (Roads.Num() > 0)
	{
		const FBSNetLoadRoute& Road = Ground->Routes[Roads[Random.RandRange(0, Roads.Num() - 1)]];
		const FVector2D Place = Road.Points[Random.RandRange(0, Road.Points.Num() - 1)];
		if (!GoTo(Here, Place, EAim::About, Now))
		{
			WaitUntil = Now + 1.0;
		}
		return;
	}
	const FVector2D Place = Home + FVector2D(Random.FRandRange(-2500.f, 2500.f), Random.FRandRange(-2500.f, 2500.f));
	if (!GoTo(Here, Place, EAim::About, Now))
	{
		WaitUntil = Now + 1.0;
	}
}

bool UBSNetLoadBot::GoTo(const FVector2D& Here, const FVector2D& Place, EAim InAim, double Now)
{
	Path.Reset();
	PathAt = 0;
	FVector2D Goal = Place;
	if (HasWalk())
	{
		const FBSNetLoadWalk& Walk = Ground->GetWalk();
		static const TSet<FIntPoint> Nothing;
		FIntPoint Near;
		float Length = 0.f;
		if (!Walk.Nearest(Here, 400.f, Nothing, Near))
		{
			// He stands where the host has no ground for him (the server put him there, or a fight took him over the
			// edge of what was read): first back onto it by the shortest line, then he chooses again.
			if (!Walk.Nearest(Here, 8000.f, Ground->Blocked, Near))
			{
				++NoWays;
				return false;
			}
			Goal = Walk.PlaceOf(Near);
			InAim = EAim::About;
			Path.Add(Goal);
			++OffGround;
		}
		else if (!Walk.FindPath(Here, Place, Ground->Blocked, Path, Length))
		{
			++NoWays;
			return false;
		}
		else
		{
			PathAt = Path.Num() > 1 ? 1 : 0;
		}
	}
	else
	{
		// (No ground read for this map: straight there, on whatever floor the host gave it.)
		Path.Add(Place);
	}
	Do = EDo::Walk;
	Aim = InAim;
	GoalPlace = Goal;
	ProgressAt = Now;
	ProgressFrom = Here;
	StuckOnWay = 0;
	return true;
}

void UBSNetLoadBot::Arrived(UWorld* World, const FVector2D& Here, double Now)
{
	Path.Reset();
	switch (Aim)
	{
	case EAim::Camp:
		Do = EDo::AtCamp;
		AtCampSince = Now;
		break;
	case EAim::Trader:
		if (TraderAt != INDEX_NONE && FVector2D::Distance(Here, Ground->Routes[TraderAt].Points[0]) <= TraderCm + 300.0)
		{
			Do = EDo::Trade;
			TradeSteps = 0;
			BoughtHere = 0;
			NextTradeAt = Now + 1.0;
			++TradeVisits;
		}
		else
		{
			// (Its way ended short of him: the walked ground does not come near enough.)
			KillsThisTrip = 0;
			LastTradeAt = Now;
			Do = EDo::Begin;
		}
		break;
	default:
		// A look round before the next place.
		WaitUntil = Now + Random.FRandRange(0.5f, 2.5f);
		Do = (bFight && Camps.Num() > 0) ? EDo::AtCamp : EDo::Begin;
		break;
	}
}

void UBSNetLoadBot::TradeStep(UWorld* World, const FVector2D& Here, double Now)
{
	if (Now < NextTradeAt)
	{
		return;
	}
	// One thing a click: a player's hand, and the bag takes one request at a time.
	NextTradeAt = Now + Random.FRandRange(0.7f, 1.3f);
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(World);
	const UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	const FName Npc = (TraderAt != INDEX_NONE) ? FName(*Ground->Routes[TraderAt].Id) : NAME_None;
	bool bMore = false;
	if (Items && Bag && !Npc.IsNone() && ++TradeSteps <= 14)
	{
		// What it took from the creatures goes first.
		const TArray<FBSBagSlot>& Slots = Bag->ReadSlots();
		for (int32 Slot = 0; Slot < Slots.Num() && !bMore; ++Slot)
		{
			if (Slots[Slot].Count > 0 && !Bought.Contains(Slots[Slot].ItemId) && Items->GetSellPrice(Slots[Slot].ItemId) > 0)
			{
				if (Items->Sell(Npc, Slot, Slots[Slot].Count) == EBSItemResult::Done)
				{
					++SellAsks;
				}
				bMore = true;
			}
		}
		// Then, once or twice, the cheapest thing that heals when eaten or drunk that it can pay for and carry; where he
		// has none, the cheapest thing at all (a purchase all the same, kept and never sold).
		if (!bMore && BoughtHere < 1 + Number % 2)
		{
			TArray<FBSVendorOffer> Offers;
			Items->GetVendorStock(Npc, Offers);
			const FBSVendorOffer* Best = nullptr;
			bool bBestHeals = false;
			for (const FBSVendorOffer& Offer : Offers)
			{
				if (!Offer.bCanAfford || !Offer.bFits)
				{
					continue;
				}
				const FBSItemSpec* Spec = Items->FindItem(Offer.ItemId);
				const bool bHeals = Spec && Spec->bUsable && Spec->bConsumed && (Spec->HealNow > 0.f || Spec->HealOverSeconds > 0.f);
				if (!Best || (bHeals && !bBestHeals) || (bHeals == bBestHeals && Offer.PriceSilver < Best->PriceSilver))
				{
					Best = &Offer;
					bBestHeals = bHeals;
				}
			}
			if (Best)
			{
				if (Items->Buy(Npc, Best->ItemId, 1) == EBSItemResult::Done)
				{
					++BuyAsks;
					++BoughtHere;
					Bought.Add(Best->ItemId);
					if (bBestHeals)
					{
						Food.Add(Best->ItemId);
					}
				}
				bMore = true;
			}
		}
	}
	if (!bMore)
	{
		KillsThisTrip = 0;
		LastTradeAt = Now;
		Do = EDo::Begin;
		WaitUntil = Now + 1.0;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// The hands: the hero's steering and the keys of the fight, each frame.

void UBSNetLoadBot::PressSkill(UBSCombatSubsystem& Combat, UBSCombatComponent& Player, double Now)
{
	if (Now < NextKeyAt || Player.IsCasting())
	{
		return;
	}
	NextKeyAt = Now + Random.FRandRange(0.4f, 0.8f);
	// The next slot of the bar that can be used now, going round: a key a player would press.
	for (int32 Try = 1; Try <= 10; ++Try)
	{
		const int32 Slot = (LastSlot + Try - 1) % 10 + 1;
		FBSSkillSpec Skill;
		if (!Player.GetSkillInSlot(Slot, Skill))
		{
			continue;
		}
		const bool bHeals = Skill.HealMax > 0.f && Skill.DamageMax <= 0.f;
		if (bHeals && Player.GetHealth() > 0.6f * Player.GetMaxHealth())
		{
			continue;
		}
		if (Player.CanUseSkill(Slot) != EBSSkillResult::Started)
		{
			continue;
		}
		LastSlot = Slot;
		if (Combat.UsePlayerSkill(Slot) == EBSSkillResult::Started)
		{
			++SkillsUsed;
		}
		else
		{
			++SkillsNot;
		}
		return;
	}
}

void UBSNetLoadBot::Stuck(const FVector2D& Here, const FVector2D& To, double Now)
{
	++Stucks;
	++StuckOnWay;
	// The second time at one place: something stands there that the ground's reading did not see. The points ahead
	// are marked for every client of this host, and the ways go round them.
	if (HasWalk() && FVector2D::Distance(Here, LastStuckAt) < 200.0)
	{
		const FBSNetLoadWalk& Walk = Ground->GetWalk();
		const FIntPoint Ahead = Walk.PointOf(Here + (To - Here).GetSafeNormal() * 110.0);
		const FIntPoint Mine = Walk.PointOf(Here);
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const FIntPoint Point(Ahead.X + Dx, Ahead.Y + Dy);
				if (Point != Mine)
				{
					Ground->Blocked.Add(Point);
				}
			}
		}
	}
	LastStuckAt = Here;
	Path.Reset();
	if (Stucks <= 40)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d is stopped at %.0f,%.0f on its way to %.0f,%.0f (%s; time %d on this way, %d in all; %d points marked in this host)"),
			Number, Here.X, Here.Y, To.X, To.Y, Foe.IsValid() ? TEXT("to the one it fights") : Aim == EAim::Trader ? TEXT("to a trader") : Aim == EAim::Camp ? TEXT("to its camp") : TEXT("about"),
			StuckOnWay, Stucks, Ground ? Ground->Blocked.Num() : 0);
	}
	if (Foe.IsValid())
	{
		if (StuckOnWay >= 2)
		{
			// It cannot come to him: another one, and not this one for a while.
			++LostFoes;
			Avoid = Foe;
			AvoidUntil = Now + 40.0;
			Foe = nullptr;
			LastFightAt = Now;
		}
		NextFoeWayAt = 0.0;
		return;
	}
	if (StuckOnWay >= 4)
	{
		// This place is not to be had: the next camp, or another place.
		if (Aim == EAim::Camp && Camps.Num() > 1)
		{
			CampAt = (CampAt + 1) % Camps.Num();
		}
		else if (Aim == EAim::Trader)
		{
			KillsThisTrip = 0;
			LastTradeAt = Now;
		}
		Do = EDo::Begin;
		return;
	}
	const int32 Keep = StuckOnWay;
	if (GoTo(Here, GoalPlace, Aim, Now))
	{
		StuckOnWay = Keep;
	}
	else
	{
		Do = EDo::Begin;
	}
}

void UBSNetLoadBot::Move(UWorld* World, UBSCombatSubsystem& Combat, UBSCombatComponent& Player, ACharacter* Hero, IBSHeroPawn& HeroBody, double Now)
{
	if (Player.IsDead())
	{
		return;
	}
	const FVector2D Here(Hero->GetActorLocation());
	FVector2D To = Here;
	bool bGo = false;
	if (UBSCombatComponent* Aimed = Foe.Get())
	{
		const FVector2D There(Aimed->GetUnitLocation());
		const float Gap = Player.GetDistanceTo(Aimed);
		if (Gap > WantGap)
		{
			// Up to him: straight over open ground, else round what stands between.
			if (!HasWalk() || Gap < 250.f || Ground->GetWalk().Straight(Here, There, Ground->Blocked))
			{
				Path.Reset();
				To = There;
				bGo = true;
			}
			else
			{
				// (A way at most every 1.5 s; between two, where the last way has ended short of him, straight at him.)
				if (Now >= NextFoeWayAt)
				{
					NextFoeWayAt = Now + 1.5;
					float Length = 0.f;
					if (Ground->GetWalk().FindPath(Here, There, Ground->Blocked, Path, Length))
					{
						PathAt = Path.Num() > 1 ? 1 : 0;
					}
					else
					{
						++NoWays;
						++LostFoes;
						Avoid = Aimed;
						AvoidUntil = Now + 40.0;
						Foe = nullptr;
						LastFightAt = Now;
						return;
					}
				}
				while (PathAt < Path.Num() && FVector2D::Distance(Here, Path[PathAt]) < PassCm)
				{
					++PathAt;
				}
				if (PathAt < Path.Num())
				{
					To = Path[PathAt];
					bGo = true;
				}
				else
				{
					To = There;
					bGo = true;
				}
			}
		}
		// Never over the edge of the ground the host has: beyond it this client has nothing under its hero. He waits
		// for the foe to come to him, and lets it go if it does not.
		if (bGo && HasWalk())
		{
			const FBSNetLoadWalk& Walk = Ground->GetWalk();
			const FIntPoint Ahead = Walk.PointOf(Here + (To - Here).GetSafeNormal() * FMath::Min(100.0, FVector2D::Distance(Here, To)));
			if (!(Walk.At(Ahead.X, Ahead.Y) & FBSNetLoadWalk::Walk))
			{
				bGo = false;
				if (EdgeSince <= 0.0)
				{
					EdgeSince = Now;
				}
				else if (Now - EdgeSince > 4.0)
				{
					EdgeSince = 0.0;
					++LostFoes;
					Avoid = Aimed;
					AvoidUntil = Now + 40.0;
					Foe = nullptr;
					Path.Reset();
					LastFightAt = Now;
					Do = (Do == EDo::Walk) ? EDo::Begin : Do;
					return;
				}
			}
			else
			{
				EdgeSince = 0.0;
			}
		}
		if (bGo)
		{
			HeroBody.SetFacingYaw(YawOf(To - Here));
		}
		else
		{
			// In reach: he faces him, stands, and presses his keys.
			HeroBody.SetFacingYaw(YawOf(There - Here));
			PressSkill(Combat, Player, Now);
		}
	}
	else if (Do == EDo::Walk)
	{
		while (PathAt < Path.Num() && FVector2D::Distance(Here, Path[PathAt]) < (PathAt + 1 == Path.Num() ? ArriveCm : PassCm))
		{
			++PathAt;
		}
		if (PathAt < Path.Num())
		{
			To = Path[PathAt];
			bGo = true;
			HeroBody.SetFacingYaw(YawOf(To - Here));
		}
	}
	if (!bGo)
	{
		ProgressAt = Now;
		ProgressFrom = Here;
		return;
	}
	Hero->AddMovementInput(FVector((To - Here).GetSafeNormal(), 0.0), 1.f);
	// Does he get on? A hero who wants to walk and stays is stopped by something.
	if (Now - ProgressAt >= 1.2)
	{
		const bool bStays = FVector2D::Distance(Here, ProgressFrom) < 45.0;
		ProgressAt = Now;
		ProgressFrom = Here;
		if (bStays)
		{
			Stuck(Here, To, Now);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------

FString UBSNetLoadBot::Describe(const UWorld* World) const
{
	const ACharacter* Hero = Body(World);
	if (!Hero)
	{
		return TEXT("play=none");
	}
	const FVector At = Hero->GetActorLocation();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(World);
	const UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	int32 Stacks = 0;
	if (Bag)
	{
		for (const FBSBagSlot& Slot : Bag->ReadSlots())
		{
			Stacks += Slot.Count > 0 ? 1 : 0;
		}
	}
	return FString::Printf(TEXT("play=%s at=%.0f,%.0f,%.0f walked_m=%.0f level=%d health=%.0f/%.0f silver=%d bag=%d fights=%d kills=%d lost=%d deaths=%d skills=%d skills_not=%d trader_visits=%d sells=%d buys=%d eat_asks=%d eaten=%d eat_refused=%d said=%d stuck=%d no_way=%d off_ground=%d put_back=%d"),
		DoWord(static_cast<int32>(Do), Foe.IsValid()), At.X, At.Y, At.Z, Walked / 100.0, Player ? Player->GetLevel() : 0, Player ? Player->GetHealth() : 0.f, Player ? Player->GetMaxHealth() : 0.f,
		Bag ? Bag->GetMoney() : 0, Stacks, Fights, Kills, LostFoes, Deaths, SkillsUsed, SkillsNot, TradeVisits, SellAsks, BuyAsks, EatAsks, Eaten, EatNot, Said, Stucks, NoWays, OffGround, Jumps);
}

// ---------------------------------------------------------------------------------------------------------------
// What a light client's hands do when a words file says so (-BSLoadWords): the same calls the game's chat box and
// windows make, so the server hears a player's request and nothing of a test.

#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD
namespace
{
	void CommandLoadDo(const TArray<FString>& Args, UWorld* World)
	{
		if (!FBSNet::IsJoinedClient(World) || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoadDo: want invite <name> | accept | leave | say, zone or party <words> | whisper <name> <words>, on a client joined to a server"));
			return;
		}
		UBSPartySubsystem* Party = UBSPartySubsystem::Get(World);
		const FString& What = Args[0];
		FString Rest = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
		if (What == TEXT("invite") && Party && Args.Num() > 1)
		{
			Party->SendInvite(nullptr, Rest);
		}
		else if (What == TEXT("accept") && Party)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoadDo: accept: %s"), Party->SendAnswer(true) ? TEXT("sent") : TEXT("NO invite waits here"));
		}
		else if (What == TEXT("leave") && Party)
		{
			Party->SendLeave();
		}
		else if (UBSChatSubsystem* Chat = UBSChatSubsystem::Get(World); Chat && Args.Num() > 1 && (What == TEXT("say") || What == TEXT("zone") || What == TEXT("party")))
		{
			Chat->PostFromPlayer(What == TEXT("say") ? EBSChatChannel::Say : What == TEXT("zone") ? EBSChatChannel::Zone : EBSChatChannel::Party, Rest);
		}
		else if (Chat && Args.Num() > 2 && What == TEXT("whisper"))
		{
			Chat->PostFromPlayer(EBSChatChannel::Whisper, FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")), Args[1]);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoadDo: no such word: %s"), *What);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GBSLoadDo(TEXT("BSLoadDo"), TEXT("BSLoadDo invite <name> | accept | leave | say, zone or party <words> | whisper <name> <words>: a light client asks the server for it, as a player's window does"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandLoadDo));
}
#endif
