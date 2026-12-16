// A test's hands for fights (BSQuestFight): the hero fights as a player would, so that a test script, which can only
// press things at fixed times, can play a quest that asks for kills against creatures that stroll, rush and bite.
// It uses nothing a player has not: the target, the action bar's slots, his legs. Part of UBSQuestSubsystem.

#include "BSQuestSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSPlayerKeys.h"
#include "BrokenSky.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** A creature's brain, if the actor is a creature's body: the tests ask what it does through it. */
	const IBSCombatBrain* TestBrainOf(const AActor* Body)
	{
		return Cast<IBSCombatBrain>(const_cast<AActor*>(Body));
	}
}

void UBSQuestSubsystem::StartTestFight(FName CreatureId, int32 Count, float Seconds, const FVector2D* Towards)
{
	TestFight = FTestFight();
	TestFight.bRunning = true;
	TestFight.Kind = CreatureId;
	TestFight.Wanted = FMath::Max(Count, 1);
	TestFight.Started = Now;
	TestFight.Deadline = Now + FMath::Max(Seconds, 1.f);
	if (Towards)
	{
		TestFight.bHasTowards = true;
		TestFight.Towards = *Towards;
	}
	const UBSCombatComponent* Player = GetPlayerCombat();
	TestFight.LevelLow = TestFight.LevelHigh = Player ? Player->GetLevel() : 0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %d x %s within %.0f s; the hero is level %d %s with %.0f of %.0f health"), TestFight.Wanted, *CreatureId.ToString(), Seconds,
		Player ? Player->GetLevel() : 0, Player ? *Player->GetClassId().ToString() : TEXT("?"), Player ? Player->GetHealth() : 0.f, Player ? Player->GetMaxHealth() : 0.f);
}

void UBSQuestSubsystem::StopTestFight(const TCHAR* Why, bool bError)
{
	if (!TestFight.bRunning)
	{
		return;
	}
	TestFight.bRunning = false;
	const UBSCombatComponent* Player = GetPlayerCombat();
	if (TestFight.bClear)
	{
		// At a camp: what fell, and what it cost him, blow by blow.
		FString Fell;
		int32 FellCount = 0;
		for (const TPair<FString, int32>& Each : TestFight.Fallen)
		{
			Fell += FString::Printf(TEXT("%s%d %s"), Fell.IsEmpty() ? TEXT("") : TEXT(", "), Each.Value, *Each.Key);
			FellCount += Each.Value;
		}
		FString Cost;
		TestFight.Hurt.KeySort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		for (const TPair<FName, FIntPoint>& Each : TestFight.Hurt)
		{
			Cost += FString::Printf(TEXT("%s%s %d x, %d"), Cost.IsEmpty() ? TEXT("") : TEXT("; "), *Each.Key.ToString(), Each.Value.X, Each.Value.Y);
		}
		const float Most = Player ? Player->GetMaxHealth() : 0.f;
		const float Lowest = TestFight.LowestHealth > 1.e8f ? Most : TestFight.LowestHealth;
		const FString Told = FString::Printf(TEXT("BSQuestFight: %s: the camp at x=%.0f y=%.0f: %d fell (%s) in %.1f s (%d rests, %.1f s of them); %d pulls, at most %d at him at once; %d skills used; %d tells stepped out of (%d not: an edge); health lost %.0f (%s), lowest health %.0f of %.0f (%.0f%%); the hero is level %d %s"),
			Why, TestFight.Centre.X, TestFight.Centre.Y, FellCount, Fell.IsEmpty() ? TEXT("nothing") : *Fell, Now - TestFight.Started, TestFight.Rests, TestFight.RestSeconds, TestFight.Pulls, TestFight.MostAtHim, TestFight.Swings,
			TestFight.Dodges, TestFight.EdgesRefused, TestFight.HealthLost, Cost.IsEmpty() ? TEXT("no blow") : *Cost, Lowest, Most, Most > 0.f ? 100.f * Lowest / Most : 0.f, Player ? Player->GetLevel() : 0,
			Player ? *Player->GetClassId().ToString() : TEXT("?"));
		if (bError)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
		}
		else if (TestFight.Radius > 0.f || FellCount > 0 || TestFight.HealthLost > 0.f)
		{
			// (On a leg of his way with nothing at him there is nothing to say.)
			UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
		}
		// The script's next line was written for the longest fight: it need not be waited for. A fight that failed
		// ends its round: the script goes on at its next BSQuestRound line, if it has one.
		const UWorld* World = GetWorld();
		if (IBSPlayerKeys* Keys = World ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr)
		{
			if (!bError || !Keys->SkipTestTo(TEXT("BSQuestRound"), 1.f))
			{
				Keys->SkipTestWait(1.f);
			}
		}
		return;
	}
	const FString Line = FString::Printf(TEXT("BSQuestFight: %s: %d of %d %s fell in %.1f s (%.1f s of them resting); %d swings; %d rushes stepped out of; health lost %.0f, lowest %.0f of %.0f; the hero is level %d %s"),
		Why, TestFight.Killed, TestFight.Wanted, *TestFight.Kind.ToString(), Now - TestFight.Started, TestFight.RestSeconds, TestFight.Swings, TestFight.Sidesteps, TestFight.HealthLost,
		TestFight.LowestHealth > 1.e8f ? 0.f : TestFight.LowestHealth, Player ? Player->GetMaxHealth() : 0.f, Player ? Player->GetLevel() : 0, Player ? *Player->GetClassId().ToString() : TEXT("?"));
	if (bError)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
}

void UBSQuestSubsystem::UpdateTestFight(float DeltaTime)
{
	if (!TestFight.bRunning)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	if (!Hero || !Player || !Creatures)
	{
		StopTestFight(TEXT("no hero, or no combat"), true);
		return;
	}

	// What the fight costs him.
	const float Health = Player->GetHealth();
	if (TestFight.LastHealth >= 0.f && Health < TestFight.LastHealth)
	{
		TestFight.HealthLost += TestFight.LastHealth - Health;
	}
	TestFight.LastHealth = Health;
	TestFight.LowestHealth = FMath::Min(TestFight.LowestHealth, Health);
	// (A test that wants a level throughout asks BSQuestExpectLevel: a kill on the way must not lift him.)
	TestFight.LevelLow = TestFight.LevelLow > 0 ? FMath::Min(TestFight.LevelLow, Player->GetLevel()) : Player->GetLevel();
	TestFight.LevelHigh = FMath::Max(TestFight.LevelHigh, Player->GetLevel());

	if (Player->IsDead())
	{
		StopTestFight(TestFight.bMayDie ? TEXT("the hero died, as this test means him to") : TEXT("the hero died"), !TestFight.bMayDie);
		return;
	}
	if (Now >= TestFight.Deadline)
	{
		StopTestFight(TEXT("the time ran out"), true);
		return;
	}
	if (TestFight.bClear)
	{
		UpdateTestClear(DeltaTime, Hero, Controller, Combat, Player);
		return;
	}

	// The foe: counted when it has fallen.
	AActor* Foe = TestBrainOf(TestFight.Foe.Get()) ? TestFight.Foe.Get() : nullptr;
	if (Foe && TestBrainOf(Foe)->GetCombat()->IsDead())
	{
		++TestFight.Killed;
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s number %d fell after %.1f s; the hero has %.0f of %.0f health"), *TestFight.Kind.ToString(), TestFight.Killed, Now - TestFight.FoeSince,
			Health, Player->GetMaxHealth());
		TestFight.Foe = nullptr;
		Foe = nullptr;
		Player->ClearTarget();
		if (TestFight.Killed >= TestFight.Wanted)
		{
			StopTestFight(TEXT("done"), false);
			return;
		}
	}
	const FVector Eye = Hero->GetActorLocation();

	// Between fights he gets his breath back: health returns out of combat.
	if (!Foe)
	{
		// He stands until it is (combat lets go of him a few seconds after the last blow); if something bites him
		// while he stands, that one is fought first.
		const float Share = Player->GetHealthShare();
		const bool bBitten = TestFight.bResting && Health < TestFight.RestHealth - 0.5f;
		if (!bBitten && (TestFight.bResting ? Share < 0.9f : Share < 0.6f))
		{
			if (!TestFight.bResting)
			{
				TestFight.bResting = true;
				TestFight.RestStarted = Now;
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: the hero rests with %.0f of %.0f health"), Health, Player->GetMaxHealth());
			}
			TestFight.RestHealth = Health;
			return;
		}
		if (TestFight.bResting)
		{
			TestFight.RestSeconds += static_cast<float>(Now - TestFight.RestStarted);
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s after %.1f s of rest, with %.0f of %.0f health"), bBitten ? TEXT("bitten") : TEXT("rested"), Now - TestFight.RestStarted, Health, Player->GetMaxHealth());
		}
		TestFight.bResting = false;

		// The nearest living one: at a camp's edge that is one, not the herd.
		Foe = Creatures->FindNearestOfKind(TestFight.Kind, Eye, 9000.f);
		if (!Foe)
		{
			if (TestFight.bHasTowards)
			{
				const FVector To(TestFight.Towards.X - Eye.X, TestFight.Towards.Y - Eye.Y, 0.0);
				if (To.SizeSquared() > FMath::Square(300.0))
				{
					Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(To.Rotation().Yaw));
					Hero->AddMovementInput(To.GetSafeNormal(), 1.f);
				}
			}
			if (Now >= TestFight.NextNote)
			{
				TestFight.NextNote = Now + 5.0;
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: no living %s with a body within 90 m of x=%.0f y=%.0f%s"), *TestFight.Kind.ToString(), Eye.X, Eye.Y,
					TestFight.bHasTowards ? TEXT("; walking towards the camp") : TEXT(""));
			}
			return;
		}
		TestFight.Foe = Foe;
		TestFight.FoeSince = Now;
		Player->SetTarget(TestBrainOf(Foe)->GetCombat());
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: the target is a %s %.0f cm away"), *TestFight.Kind.ToString(), FVector::Dist2D(Foe->GetActorLocation(), Eye));
	}
	if (Player->GetTarget() != TestBrainOf(Foe)->GetCombat())
	{
		Player->SetTarget(TestBrainOf(Foe)->GetCombat());
	}

	const FVector ToFoe = (Foe->GetActorLocation() - Eye).GetSafeNormal2D();
	const float Yaw = static_cast<float>(ToFoe.Rotation().Yaw);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	FRotator Control = Controller->GetControlRotation();
	Control.Yaw = FMath::FixedTurn(Control.Yaw, Yaw, 120.f * DeltaTime);
	Controller->SetControlRotation(Control);

	// Its rush is told before it comes: out of its line, sideways, for as long as the tell shows and it runs.
	const EBSRushPhase Rush = TestBrainOf(Foe)->GetRushPhase();
	if (Rush == EBSRushPhase::Tell || Rush == EBSRushPhase::Rush)
	{
		if (!TestFight.bInTell)
		{
			TestFight.bInTell = true;
			++TestFight.Sidesteps;
			TestFight.SideSign = -TestFight.SideSign;
		}
		Hero->AddMovementInput(FVector(-ToFoe.Y, ToFoe.X, 0.0) * TestFight.SideSign, 1.f);
		return;
	}
	TestFight.bInTell = false;

	// Into reach of the first skill, then whatever is ready: the stronger slots first, the first skill when nothing else is.
	FBSSkillSpec First;
	const float Reach = Player->GetSkillInSlot(1, First) ? First.Range : 250.f;
	const float Distance = Player->GetDistanceTo(TestBrainOf(Foe)->GetCombat());
	if (Distance > FMath::Max(Reach - 40.f, 60.f))
	{
		Hero->AddMovementInput(ToFoe, 1.f);
		return;
	}
	if (Player->IsCasting())
	{
		return;
	}
	for (const int32 Slot : { 3, 2, 1 })
	{
		if (Player->CanUseSkill(Slot) == EBSSkillResult::Started && Combat->UsePlayerSkill(Slot) == EBSSkillResult::Started)
		{
			++TestFight.Swings;
			break;
		}
	}
}

// ------------------------------------------------------------------------------------------------ a test's hands at a camp

namespace
{
	/** The creatures that live within Radius of a camp's middle (across; whatever their height) and can be fought. */
	void CampLiving(const UBSCreatureSubsystem* Creatures, const FVector2D& Centre, float Radius, const FVector& Eye, TArray<ABSCreature*>& Out)
	{
		Out.Reset();
		TArray<ABSCreature*> Round;
		Creatures->GetCreaturesNear(FVector(Centre.X, Centre.Y, Eye.Z), Radius + 20000.f, Round);
		for (ABSCreature* Beast : Round)
		{
			const UBSCombatComponent* Unit = Beast->GetCombat();
			// (Who lives there: by its home, wherever it has strolled or been drawn to.)
			if (Unit && !Unit->IsDead() && Beast->GetState() != EBSCreatureState::Dead && FVector2D::DistSquared(FVector2D(Beast->GetHome()), Centre) <= FMath::Square(static_cast<double>(Radius)))
			{
				Out.Add(Beast);
			}
		}
	}
}

void UBSQuestSubsystem::StartTestWalkXY(const FVector2D& To, float StopDistance, float Seconds)
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestWalkXY: no hero"));
		return;
	}
	bWalkXY = true;
	WalkXYTo = To;
	WalkXYStop = FMath::Max(StopDistance, 40.f);
	WalkXYStarted = Now;
	WalkXYDeadline = Now + FMath::Max(Seconds, 1.f);
	WalkXYFrom = Hero->GetActorLocation();
	WalkXYLegs.Start(WalkXYFrom, Now);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestWalkXY: the hero sets off from x=%.0f y=%.0f z=%.0f for x=%.0f y=%.0f, %.0f cm away"), WalkXYFrom.X, WalkXYFrom.Y, WalkXYFrom.Z, To.X, To.Y,
		FVector2D::Distance(FVector2D(WalkXYFrom), To));
}

void UBSQuestSubsystem::UpdateTestWalkXY(float DeltaTime)
{
	if (!bWalkXY)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Hero || !Player)
	{
		bWalkXY = false;
		return;
	}
	auto End = [this, Controller](bool bFailed = false)
	{
		bWalkXY = false;
		if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Controller))
		{
			// (A leg he could not walk ends the round: what follows was written for a hero who is there.)
			if (!bFailed || !Keys->SkipTestTo(TEXT("BSQuestRound"), 1.f))
			{
				Keys->SkipTestWait(0.6f);
			}
		}
	};
	const FVector Here = Hero->GetActorLocation();
	const FVector To(WalkXYTo.X - Here.X, WalkXYTo.Y - Here.Y, 0.0);
	const double Distance = To.Size();
	if (Distance <= WalkXYStop)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestWalkXY: yes, the hero is %.0f cm from x=%.0f y=%.0f after %.1f s and %.0f cm of the way; he stands at x=%.0f y=%.0f z=%.0f"), Distance, WalkXYTo.X, WalkXYTo.Y,
			Now - WalkXYStarted, FVector::Dist2D(WalkXYFrom, Here), Here.X, Here.Y, Here.Z);
		End();
		return;
	}
	if (Player->IsDead())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestWalkXY: NO, the hero died on the way, at x=%.0f y=%.0f z=%.0f"), Here.X, Here.Y, Here.Z);
		End(true);
		return;
	}
	// Something fights him: a player turns to it. The order is over, and the script's next line (a camp's fight) begins.
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(Player, 3000.f, Near);
	for (const UBSCombatComponent* Unit : Near)
	{
		const IBSCombatBrain* Beast = TestBrainOf(Unit->GetOwner());
		if (Beast && Unit->GetTarget() == Player && Beast->GetState() == EBSCreatureState::Fight)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestWalkXY: %s attacks the hero %.0f cm short of x=%.0f y=%.0f (he is at x=%.0f y=%.0f z=%.0f): the walk ends there"), *Unit->GetUnitName(), Distance, WalkXYTo.X, WalkXYTo.Y,
				Here.X, Here.Y, Here.Z);
			End();
			return;
		}
	}
	const bool bHeld = WalkXYLegs.Held(Here, Now) > 6.0;
	if (bHeld || Now > WalkXYDeadline)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestWalkXY: NO, the hero is still %.0f cm from x=%.0f y=%.0f after %.1f s; he stands at x=%.0f y=%.0f z=%.0f (%s)"), Distance, WalkXYTo.X, WalkXYTo.Y, Now - WalkXYStarted,
			Here.X, Here.Y, Here.Z, bHeld ? TEXT("he has not moved for 6 s: something is in the way") : TEXT("the time ran out"));
		End(true);
		return;
	}
	const FVector Direction = WalkXYLegs.Way(Here, To / Distance, Now, DeltaTime, TEXT("BSQuestWalkXY"));
	const float Yaw = static_cast<float>(Direction.Rotation().Yaw);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->AddMovementInput(Direction, 1.f);
	FRotator Control = Controller->GetControlRotation();
	Control.Yaw = FMath::FixedTurn(Control.Yaw, Yaw, 200.f * DeltaTime);
	Controller->SetControlRotation(Control);
}

void UBSQuestSubsystem::StartTestClear(const FVector2D& Centre, float Radius, float Seconds, float RestUnder, int32 DieMode, int32 Goal)
{
	TestFight = FTestFight();
	TestFight.bRunning = true;
	TestFight.bClear = true;
	TestFight.Centre = Centre;
	TestFight.Radius = FMath::Max(Radius, 0.f);   // (0: no camp of his own choosing; he fights only what attacks him)
	TestFight.RestUnder = FMath::Clamp(RestUnder, 0.f, 0.94f);
	TestFight.DieMode = FMath::Clamp(DieMode, 0, 2);
	TestFight.bMayDie = TestFight.DieMode != 0;
	TestFight.Goal = FMath::Max(Goal, 0);
	TestFight.bExpectQuiet = Goal < 0;
	TestFight.Started = Now;
	TestFight.Deadline = Now + FMath::Max(Seconds, 1.f);
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	TestFight.KillsAtStart = Combat ? Combat->GetPlayerKills() : 0;
	TestFight.LevelLow = TestFight.LevelHigh = Player ? Player->GetLevel() : 0;
	FString Names;
	int32 Living = 0;
	float Away = 0.f;
	if (Player && Creatures)
	{
		Player->OnDamageTaken.AddUniqueDynamic(this, &UBSQuestSubsystem::HandleTestHurt);
		TArray<ABSCreature*> Camp;
		CampLiving(Creatures, Centre, TestFight.Radius, Player->GetUnitLocation(), Camp);
		Living = Camp.Num();
		for (const ABSCreature* Beast : Camp)
		{
			Names += FString::Printf(TEXT("%s%s %.0f of %.0f"), Names.IsEmpty() ? TEXT("") : TEXT(", "), *Beast->GetCombat()->GetUnitName(), Beast->GetCombat()->GetHealth(), Beast->GetCombat()->GetMaxHealth());
		}
		Away = static_cast<float>(FVector2D::Distance(FVector2D(Player->GetUnitLocation()), Centre));
	}
	if (TestFight.Radius <= 0.f)
	{
		return;   // (on a leg of his way: he fights only what attacks him, and says so only if something did)
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestClear: the camp within %.0f cm of x=%.0f y=%.0f: %d live there (%s); the hero is level %d %s with %.0f of %.0f health, %.0f cm from its middle; he rests under %.0f%%%s%s"),
		TestFight.Radius, Centre.X, Centre.Y, Living, *Names, Player ? Player->GetLevel() : 0, Player ? *Player->GetClassId().ToString() : TEXT("?"), Player ? Player->GetHealth() : 0.f, Player ? Player->GetMaxHealth() : 0.f, Away,
		TestFight.RestUnder * 100.f, TestFight.DieMode == 1 ? TEXT("; THIS TEST MEANS HIM TO DIE") : TestFight.DieMode == 2 ? TEXT("; THIS TEST MEANS HIM TO DIE OR TO END IT UNDER 15% OF HIS HEALTH") : TEXT(""),
		TestFight.Goal > 0 ? *FString::Printf(TEXT("; %d must fall"), TestFight.Goal) : TEXT(""));
}

FIntPoint UBSQuestSubsystem::GetWatchedTells(FName AbilityId) const
{
	const FIntPoint* Found = WatchedTells.Find(AbilityId);
	return Found ? *Found : FIntPoint(0, 0);
}

void UBSQuestSubsystem::StartHurtWatch()
{
	WatchedHurt.Reset();
	WatchedTells.Reset();
	bHurtWatch = true;
	if (UBSCombatComponent* Player = GetPlayerCombat())
	{
		Player->OnDamageTaken.AddUniqueDynamic(this, &UBSQuestSubsystem::HandleTestHurt);
	}
}

FIntPoint UBSQuestSubsystem::GetWatchedHurt(FName SkillId) const
{
	const FIntPoint* Found = WatchedHurt.Find(SkillId);
	return Found ? *Found : FIntPoint(0, 0);
}

void UBSQuestSubsystem::AddTestShot(const FString& What, const FString& Name)
{
	FTestShot Shot;
	Shot.What = What;
	Shot.Name = Name;
	TArray<FString> Parts;
	What.ParseIntoArray(Parts, TEXT(":"));
	Shot.bTell = Parts.Num() > 0 && Parts[0] == TEXT("tell");
	Shot.Ability = Parts.IsValidIndex(1) ? FName(*Parts[1]) : FName();
	Shot.Delay = Parts.IsValidIndex(2) ? FCString::Atof(*Parts[2]) : 0.f;
	if (Shot.Ability.IsNone() || (!Shot.bTell && !(Parts.Num() > 0 && Parts[0] == TEXT("blow"))))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestShotWhen: '%s' is neither tell:<ability id> nor blow:<ability id>:<seconds>"), *What);
		return;
	}
	TestShots.Add(Shot);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestShotWhen: the picture %s will be taken %s"), *Name, Shot.bTell ? *FString::Printf(TEXT("when the hero's target shows half the tell of %s"), *Shot.Ability.ToString())
		: *FString::Printf(TEXT("%.2f s after a creature near him has done %s"), Shot.Delay, *Shot.Ability.ToString()));
}

void UBSQuestSubsystem::LogTestShots()
{
	for (const FTestShot& Shot : TestShots)
	{
		if (Shot.bTaken)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectShots %s (%s): yes, taken"), *Shot.Name, *Shot.What);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectShots %s (%s): NO, it never happened in front of the camera"), *Shot.Name, *Shot.What);
		}
	}
}

void UBSQuestSubsystem::UpdateTestShots()
{
	if (TestShots.Num() == 0 || Now - LastTestShot < 0.7)
	{
		return;   // (a picture stalls the game for a moment: two in a row would be one)
	}
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Player)
	{
		return;
	}
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(Player, 4000.f, Near);
	for (FTestShot& Shot : TestShots)
	{
		if (Shot.bTaken)
		{
			continue;
		}
		bool bNow = false;
		FString Who;
		if (!Shot.bTell && Shot.DueAt >= 0.0)
		{
			bNow = Now >= Shot.DueAt;
		}
		else
		{
			for (const UBSCombatComponent* Unit : Near)
			{
				const IBSCombatBrain* Beast = TestBrainOf(Unit->GetOwner());
				if (!Beast || Beast->GetAbilityId() != Shot.Ability)
				{
					continue;
				}
				if (Shot.bTell && Unit->IsCasting() && Unit->GetCastShare() >= 0.5f && Player->GetTarget() == Unit)
				{
					bNow = true;
					Who = FString::Printf(TEXT("%s shows %.0f%% of it, %.0f cm from the hero"), *Unit->GetUnitName(), Unit->GetCastShare() * 100.f, Player->GetDistanceTo(Unit));
				}
				else if (!Shot.bTell && Beast->GetAbilityPhase() == EBSRushPhase::Recover)
				{
					Shot.DueAt = Now + Shot.Delay;
				}
			}
		}
		if (bNow)
		{
			Shot.bTaken = true;
			LastTestShot = Now;
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), Shot.Name + TEXT(".png")));
			FScreenshotRequest::RequestScreenshot(File, true, false);
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestShotWhen: picture %s now (%s%s)"), *Shot.Name, *Shot.What, Who.IsEmpty() ? TEXT("") : *(TEXT(": ") + Who));
			return;
		}
	}
}

void UBSQuestSubsystem::HandleTestHurt(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled)
{
	if (bHurtWatch && Amount > 0.f)
	{
		FIntPoint& Watched = WatchedHurt.FindOrAdd(SkillId);
		++Watched.X;
		Watched.Y += FMath::RoundToInt32(Amount);
	}
	if (TestFight.bRunning && TestFight.bClear && Amount > 0.f)
	{
		FIntPoint& Sum = TestFight.Hurt.FindOrAdd(SkillId);
		++Sum.X;
		Sum.Y += FMath::RoundToInt32(Amount);
		// A blow with a tell that lands on the hands all the same: where he stood, and how far his step out of that very
		// cast had got (the caster's own record: a step out of another one's blow is not his answer to this one).
		AActor* Beast = (Source && TestBrainOf(Source->GetOwner())) ? Source->GetOwner() : nullptr;
		if (Beast && Target && SkillId.ToString().StartsWith(TEXT("ab_")))
		{
			const FVector To = Target->GetUnitLocation() - Beast->GetActorLocation();
			const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To.GetSafeNormal2D(), Beast->GetActorForwardVector())), -1.f, 1.f)));
			const FTestTell* Tell = TestFight.Tells.Find(TWeakObjectPtr<AActor>(Beast));
			const bool bStepped = Tell && Tell->bStepped && Tell->Ability == SkillId;
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s's %s lands on him: he stands %.0f cm from its middle, %.0f degrees off its nose, at x=%.0f y=%.0f; %s"), *Source->GetUnitName(), *SkillId.ToString(),
				To.Size2D(), Off, Target->GetUnitLocation().X, Target->GetUnitLocation().Y,
				bStepped ? *FString::Printf(TEXT("he saw it %.2f s ago, began to step out of it %.2f s and %llu frames ago and has come %.0f cm since (his speed now %.0f cm/s)"), Now - Tell->Seen, Now - Tell->Started,
					GFrameCounter - Tell->Frame, FVector::Dist2D(Tell->From, Target->GetUnitLocation()), Target->GetOwner() ? Target->GetOwner()->GetVelocity().Size2D() : 0.0)
				: TEXT("he had not stepped out of this cast"));
		}
	}
}

bool UBSQuestSubsystem::TestGroundAhead(const ACharacter* Hero, const FVector& Way, float Step) const
{
	const UWorld* World = GetWorld();
	if (!World || !Hero)
	{
		return false;
	}
	// Ground at about the height of his feet, half a step and a step along the way: not an edge, not a wall's foot.
	const float Half = Hero->GetSimpleCollisionHalfHeight();
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Half);
	const FCollisionQueryParams Params(TEXT("BSQuestGroundAhead"), false, Hero);
	for (const float Share : { 0.5f, 1.f })
	{
		const FVector At = Feet + Way.GetSafeNormal2D() * (Step * Share);
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, At + FVector(0.0, 0.0, 120.0), At - FVector(0.0, 0.0, 140.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params) || Hit.ImpactNormal.Z < 0.6)
		{
			return false;
		}
	}
	return true;
}

void UBSQuestSubsystem::UpdateTestClear(float DeltaTime, ACharacter* Hero, APlayerController* Controller, UBSCombatSubsystem* Combat, UBSCombatComponent* Player)
{
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	const FVector Eye = Hero->GetActorLocation();
	const float Health = Player->GetHealth();

	// What fell since the last look.
	AActor* Foe = TestBrainOf(TestFight.Foe.Get()) ? TestFight.Foe.Get() : nullptr;
	if (Foe && TestBrainOf(Foe)->GetCombat()->IsDead())
	{
		++TestFight.Fallen.FindOrAdd(TestBrainOf(Foe)->GetCombat()->GetUnitName());
		++TestFight.FellCount;
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s fell after %.1f s; the hero has %.0f of %.0f health"), *TestBrainOf(Foe)->GetCombat()->GetUnitName(), Now - TestFight.FoeSince, Health, Player->GetMaxHealth());
		TestFight.Foe = nullptr;
		Foe = nullptr;
		TestFight.bPulling = false;
		Player->ClearTarget();
	}
	if (Foe && (TestBrainOf(Foe)->GetCombat()->IsEvading() || TestBrainOf(Foe)->GetState() == EBSCreatureState::Return))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s has gone home; the hero lets it go"), *TestBrainOf(Foe)->GetCombat()->GetUnitName());
		TestFight.Foe = nullptr;
		Foe = nullptr;
		TestFight.bPulling = false;
		Player->ClearTarget();
	}

	// Who is at him: every creature that fights him, whether it bites, shoots from afar or waits its turn.
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(Player, 4000.f, Near);
	TArray<AActor*> AtHim;
	for (UBSCombatComponent* Unit : Near)
	{
		AActor* Beast = Unit->GetOwner();
		const IBSCombatBrain* Brain = TestBrainOf(Beast);
		if (Brain && Unit->GetTarget() == Player && Brain->GetState() == EBSCreatureState::Fight)
		{
			AtHim.Add(Beast);
		}
	}
	TestFight.MostAtHim = FMath::Max(TestFight.MostAtHim, AtHim.Num());
	for (const AActor* Beast : AtHim)
	{
		TestFight.CameKinds.Add(TestBrainOf(Beast)->GetCreatureId());
	}
	// A leg on which nothing should come at him (his way down, past camps that fell minutes ago): what did is named.
	if (TestFight.bExpectQuiet && AtHim.Num() > 0 && !TestFight.bQuietBroken)
	{
		TestFight.bQuietBroken = true;
		FString Who;
		for (const AActor* Beast : AtHim)
		{
			const IBSCombatBrain* Brain = TestBrainOf(Beast);
			Who += FString::Printf(TEXT("%s%s (its home x=%.0f y=%.0f)"), Who.IsEmpty() ? TEXT("") : TEXT(", "), *Brain->GetCombat()->GetUnitName(), Brain->GetHome().X, Brain->GetHome().Y);
		}
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestFight: NO, on a leg where nothing should come at him %s came at him at x=%.0f y=%.0f (one that stood again too soon, or a camp in his way)"), *Who, Eye.X, Eye.Y);
	}
	// Each creature's casts as they come: one begins (its tell) with him in its reach or not, and comes to its blow or is
	// broken off. A cast that threatened him and came to its blow is counted, and whether he stepped out of that very one.
	for (UBSCombatComponent* Unit : Near)
	{
		AActor* Body = Unit->GetOwner();
		const IBSCombatBrain* Beast = TestBrainOf(Body);
		if (!Beast)
		{
			continue;
		}
		const EBSRushPhase Phase = Beast->GetAbilityPhase() != EBSRushPhase::None ? Beast->GetAbilityPhase() : Beast->GetRushPhase();
		FTestTell& Tell = TestFight.Tells.FindOrAdd(TWeakObjectPtr<AActor>(Body));
		const EBSRushPhase Was = static_cast<EBSRushPhase>(Tell.Phase);
		if (Phase == EBSRushPhase::Tell && Was != EBSRushPhase::Tell)
		{
			Tell = FTestTell();
			Tell.Ability = Beast->GetAbilityId();
		}
		FVector Way;
		if (Phase == EBSRushPhase::Tell && !Tell.bStepped && !Tell.bThreat && Unit->GetTarget() == Player && Beast->GetDodge(Player, Way))
		{
			Tell.bThreat = true;
		}
		const bool bBlow = ((Was == EBSRushPhase::Tell || Was == EBSRushPhase::Rush) && Phase == EBSRushPhase::Recover) || (Was == EBSRushPhase::Rush && Phase == EBSRushPhase::None);
		if (bBlow && Tell.bThreat && bHurtWatch)
		{
			FIntPoint& Sum = WatchedTells.FindOrAdd(Tell.Ability);
			++Sum.X;
			Sum.Y += Tell.bStepped ? 1 : 0;
		}
		Tell.Phase = static_cast<uint8>(Phase);
	}
	// His ground: where he stood when he went for one, or when the first came at him. He fights there, and goes back
	// to it when stepping out of things has carried him off (a fight that wanders pulls the next camp, or leaves the path).
	if (AtHim.Num() > 0 && !TestFight.bHasGround)
	{
		TestFight.bHasGround = true;
		TestFight.PullFrom = Eye;
	}
	const FVector ToGround = TestFight.bHasGround ? FVector(TestFight.PullFrom.X - Eye.X, TestFight.PullFrom.Y - Eye.Y, 0.0) : FVector::ZeroVector;
	const float Strayed = static_cast<float>(ToGround.Size());

	// 1. Out of what a tell announces, the way the creature itself says is out of it; not over an edge.
	bool bHold = false;
	// A tell shows at him now (he will have to step out of it): he begins nothing that holds him still.
	bool bTellAtHim = false;
	for (UBSCombatComponent* Unit : Near)
	{
		AActor* Body = Unit->GetOwner();
		const IBSCombatBrain* Beast = TestBrainOf(Body);
		if (!Beast)
		{
			continue;
		}
		// A blow he has stepped out of is still to come: he does not walk back into it.
		const bool bComing = Beast->GetRushPhase() == EBSRushPhase::Tell || Beast->GetRushPhase() == EBSRushPhase::Rush || Beast->GetAbilityPhase() == EBSRushPhase::Tell || Beast->GetAbilityPhase() == EBSRushPhase::Rush;
		bTellAtHim = bTellAtHim || (bComing && Unit->GetTarget() == Player);
		bHold = bHold || (bComing && Unit->GetTarget() == Player && Player->GetDistanceTo(Unit) < 900.f && Now < TestFight.DodgeUntil + 2.5);
		FVector Way;
		bool bEither = false;
		if (!Beast->GetDodge(Player, Way, &bEither))
		{
			continue;
		}
		// He has to see it first: a quarter of a second passes before his legs answer.
		if (!TestFight.bDodging)
		{
			if (TestFight.SeenSince < 0.0)
			{
				TestFight.SeenSince = Now;
			}
			if (Now - TestFight.SeenSince < TestFight.ReactSeconds)
			{
				bHold = true;
				break;
			}
		}
		if (TestFight.bDodging && bEither && FVector::DotProduct(Way, TestFight.DodgeWay) < 0.0)
		{
			Way = -Way;   // the same side until he is out
		}
		else if (!TestFight.bDodging && bEither && Strayed > 100.f && FVector::DotProduct(Way, ToGround) < 0.0)
		{
			Way = -Way;   // out of a line either side will do: the one that leads back towards his ground
		}
		if (!TestGroundAhead(Hero, Way, 160.f))
		{
			const FVector Side(-Way.Y, Way.X, 0.0);
			if (bEither && TestGroundAhead(Hero, -Way, 160.f))
			{
				Way = -Way;
			}
			else if (TestGroundAhead(Hero, (Way + Side).GetSafeNormal(), 160.f))
			{
				Way = (Way + Side).GetSafeNormal();
			}
			else if (TestGroundAhead(Hero, (Way - Side).GetSafeNormal(), 160.f))
			{
				Way = (Way - Side).GetSafeNormal();
			}
			else
			{
				if (!TestFight.bDodging && Now >= TestFight.NextNote)
				{
					TestFight.NextNote = Now + 2.0;
					++TestFight.EdgesRefused;
					UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: he does not step out of %s's %s: there is no ground that way (x=%.0f y=%.0f z=%.0f)"), *Unit->GetUnitName(), *Beast->GetAbilityId().ToString(), Eye.X, Eye.Y, Eye.Z);
				}
				continue;
			}
		}
		if (!TestFight.bDodging)
		{
			TestFight.bDodging = true;
			++TestFight.Dodges;
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: he steps out of %s's %s (%s), %.0f cm from it"), *Unit->GetUnitName(), *Beast->GetAbilityId().ToString(),
				Unit->IsCasting() ? *FString::Printf(TEXT("%.0f%% of its tell shown"), Unit->GetCastShare() * 100.f) : TEXT("on its way"), Player->GetDistanceTo(Unit));
		}
		// This very cast is stepped out of: its own record says when he saw it, when he began and from where.
		FTestTell& Tell = TestFight.Tells.FindOrAdd(TWeakObjectPtr<AActor>(Body));
		if (!Tell.bStepped)
		{
			Tell.bStepped = true;
			Tell.Seen = TestFight.SeenSince;
			Tell.Started = Now;
			Tell.From = Eye;
			Tell.Frame = GFrameCounter;
		}
		TestFight.DodgeWay = Way;
		TestFight.DodgeUntil = Now;
		Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(Way.Rotation().Yaw));
		Hero->AddMovementInput(Way, 1.f);
		return;
	}
	if (!bHold)
	{
		TestFight.SeenSince = -1.0;
	}
	TestFight.bDodging = false;

	// 2. Whom to fight: of those at him the nearest and weakest, one that bites before one that keeps off; the target
	// he has is kept unless another is clearly the better one. One he could not come at is left for a while.
	FBSSkillSpec First;
	const float Range = Player->GetSkillInSlot(1, First) ? First.Range : 200.f;
	const bool bBlade = Range <= 600.f;
	auto Score = [this, Player, bBlade](const AActor* Body)
	{
		const IBSCombatBrain* Beast = TestBrainOf(Body);
		return (bBlade ? 1.f : 0.3f) * Player->GetDistanceTo(Beast->GetCombat()) + 3.f * Beast->GetCombat()->GetHealth() + (Beast->IsWaiting() ? (Beast->IsEngaging() ? 300.f : 900.f) : 0.f)
			+ ((TestFight.Shunned.Get() == Body && Now < TestFight.ShunnedUntil) ? 5000.f : 0.f);
	};
	AActor* Best = nullptr;
	for (AActor* Beast : AtHim)
	{
		Best = (!Best || Score(Beast) < Score(Best)) ? Beast : Best;
	}
	if (Best && Best != Foe && (!Foe || !AtHim.Contains(Foe) || Score(Best) < Score(Foe) - 250.f))
	{
		Foe = Best;
		TestFight.Foe = Foe;
		TestFight.FoeSince = Now;
		TestFight.StuckSince = Now;
		TestFight.StuckAt = Eye;
		TestFight.HeadwayAt = Now;
		TestFight.HeadwayFrom = Player->GetDistanceTo(TestBrainOf(Foe)->GetCombat());
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: he fights %s (%.0f of %.0f health, %.0f cm away, %s); %d are at him; he stands at x=%.0f y=%.0f z=%.0f"), *TestBrainOf(Foe)->GetCombat()->GetUnitName(), TestBrainOf(Foe)->GetCombat()->GetHealth(),
			TestBrainOf(Foe)->GetCombat()->GetMaxHealth(), Player->GetDistanceTo(TestBrainOf(Foe)->GetCombat()), TestBrainOf(Foe)->IsWaiting() ? (TestBrainOf(Foe)->IsEngaging() ? TEXT("it keeps its distance") : TEXT("it waits its turn")) : TEXT("it is at him"), AtHim.Num(),
			Eye.X, Eye.Y, Eye.Z);
	}

	// 3. Nothing at him: back to his ground, a rest if he wants one, then the nearest of the camp that is left.
	if (AtHim.Num() == 0 && !Foe)
	{
		if (TestFight.bHasGround && Strayed > 200.f && Now < TestFight.BackUntil)
		{
			Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(ToGround.Rotation().Yaw));
			Hero->AddMovementInput(ToGround.GetSafeNormal(), 1.f);
			return;
		}
		// What has fallen: his foes one by one, or every kill of his since the fight began (a ring fells more than its target).
		const int32 Fell = FMath::Max(TestFight.FellCount, Combat->GetPlayerKills() - TestFight.KillsAtStart);
		// He lives. DieMode 1 meant him to die; 2 to die, or to come within 15% of it (then it is as good).
		const bool bNearDeath = TestFight.LowestHealth < 0.15f * Player->GetMaxHealth();
		const bool bLivedWrong = TestFight.DieMode == 1 || (TestFight.DieMode == 2 && !bNearDeath);
		const TCHAR* Lived = TestFight.DieMode == 0 ? TEXT("done") : TestFight.DieMode == 1 ? TEXT("the hero lives, and this test means him to die")
			: bNearDeath ? TEXT("the hero lives, with his lowest health under 15%: as near as this test wants")
			: TEXT("the hero lives with more than 15% of his health at his lowest, and this test means him to die or to come that near");
		if (TestFight.Goal > 0 && Fell >= TestFight.Goal)
		{
			StopTestFight(Lived, bLivedWrong);
			return;
		}
		if (!TestFight.Until.IsNone())
		{
			const EBSQuestState Is = GetQuestState(TestFight.Until);
			if (Is != EBSQuestState::Active)
			{
				StopTestFight(Is == EBSQuestState::ReadyToTurnIn ? TEXT("done, the quest is ready") : TEXT("NO, the quest he fights for is not in his book"), Is != EBSQuestState::ReadyToTurnIn);
				return;
			}
		}
		const float Share = Player->GetHealthShare();
		if (Share < (TestFight.bResting ? 0.95f : TestFight.RestUnder))
		{
			if (!TestFight.bResting)
			{
				TestFight.bResting = true;
				TestFight.RestStarted = Now;
				++TestFight.Rests;
				Player->ClearTarget();
				Player->SetAutoAttack(false);
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: the hero rests with %.0f of %.0f health"), Health, Player->GetMaxHealth());
			}
			return;
		}
		if (TestFight.bResting)
		{
			TestFight.bResting = false;
			TestFight.RestSeconds += static_cast<float>(Now - TestFight.RestStarted);
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: rested after %.1f s, with %.0f of %.0f health"), Now - TestFight.RestStarted, Health, Player->GetMaxHealth());
		}
		TArray<ABSCreature*> Camp;
		CampLiving(Creatures, TestFight.Centre, TestFight.Radius, Eye, Camp);
		if (!TestFight.Until.IsNone())
		{
			Camp.RemoveAll([](const ABSCreature* Beast) { return !Beast->GetCombat()->GetCreatureSpec() || !Beast->GetCombat()->GetCreatureSpec()->bHasAttack; });
		}
		Camp.Sort([Eye](const ABSCreature& A, const ABSCreature& B) { return FVector::DistSquared(A.GetActorLocation(), Eye) < FVector::DistSquared(B.GetActorLocation(), Eye); });
		if (Camp.Num() == 0)
		{
			if (!TestFight.Until.IsNone())
			{
				return;   // (He waits where he stands until the next ones are there.)
			}
			if (TestFight.Goal > 0)
			{
				// (Fell is under the goal here: the camp, or what was at him, is gone and the test's claim is not met.)
				StopTestFight(*FString::Printf(TEXT("NO, nothing is left to fight and only %d of the %d this fight must fell have fallen"), Fell, TestFight.Goal), true);
				return;
			}
			StopTestFight(Lived, bLivedWrong);
			return;
		}
		// One that goes home (led too far, or it lost him) is waited for: pulled on its way it only turns back to go home again.
		const int32 Pick = Camp.IndexOfByPredicate([](const ABSCreature* Beast) { return !Beast->GetCombat()->IsEvading() && Beast->GetState() != EBSCreatureState::Return; });
		if (Pick == INDEX_NONE)
		{
			if (TestFight.WaitHomeSince < 0.0)
			{
				TestFight.WaitHomeSince = Now;
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s goes home; he waits until it is there before he pulls it again"), *Camp[0]->GetCombat()->GetUnitName());
			}
			return;
		}
		if (TestFight.WaitHomeSince >= 0.0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: %s is home after %.1f s"), *Camp[Pick]->GetCombat()->GetUnitName(), Now - TestFight.WaitHomeSince);
			TestFight.WaitHomeSince = -1.0;
		}
		Foe = Camp[Pick];
		TestFight.Foe = Foe;
		TestFight.FoeSince = Now;
		TestFight.StuckSince = Now;
		TestFight.StuckAt = Eye;
		TestFight.HeadwayAt = Now;
		TestFight.HeadwayFrom = Player->GetDistanceTo(TestBrainOf(Foe)->GetCombat());
		++TestFight.Pulls;
		// (A hunter for a quest goes near before he calls a place his ground: what follows him further than its leash turns home.)
		const FVector FromFoe = (Eye - Foe->GetActorLocation()).GetSafeNormal2D() * 2000.0;
		TestFight.PullFrom = !TestFight.Until.IsNone() && FVector::Dist2D(Eye, Foe->GetActorLocation()) > 3000.0 ? FVector(Foe->GetActorLocation().X + FromFoe.X, Foe->GetActorLocation().Y + FromFoe.Y, Eye.Z) : Eye;
		TestFight.bHasGround = true;
		TestFight.bPulling = true;
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: pull %d: he goes for %s (at x=%.0f y=%.0f z=%.0f), %.0f cm away, with %.0f of %.0f health; %d live in the camp; he stands at x=%.0f y=%.0f z=%.0f"), TestFight.Pulls,
			*TestBrainOf(Foe)->GetCombat()->GetUnitName(), Foe->GetActorLocation().X, Foe->GetActorLocation().Y, Foe->GetActorLocation().Z, Player->GetDistanceTo(TestBrainOf(Foe)->GetCombat()), Health, Player->GetMaxHealth(), Camp.Num(), Eye.X, Eye.Y, Eye.Z);
	}
	else if (TestFight.bResting)
	{
		// Something came at him while he rested.
		TestFight.bResting = false;
		TestFight.RestSeconds += static_cast<float>(Now - TestFight.RestStarted);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: his rest is broken after %.1f s, with %.0f of %.0f health"), Now - TestFight.RestStarted, Health, Player->GetMaxHealth());
	}
	// (After a fight he has ten seconds to walk back to his ground; what is in the way then is left.)
	if (AtHim.Num() > 0 || Foe)
	{
		TestFight.BackUntil = Now + 10.0;
	}
	if (!Foe)
	{
		return;
	}

	// 4. The fight: face it, use what is ready, come into reach.
	if (Player->GetTarget() != TestBrainOf(Foe)->GetCombat())
	{
		Player->SetTarget(TestBrainOf(Foe)->GetCombat());
		Player->SetAutoAttack(true);
	}
	const FVector ToFoe = (Foe->GetActorLocation() - Eye).GetSafeNormal2D();
	const float Yaw = static_cast<float>(ToFoe.Rotation().Yaw);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	FRotator Control = Controller->GetControlRotation();
	Control.Yaw = FMath::FixedTurn(Control.Yaw, Yaw, 120.f * DeltaTime);
	Controller->SetControlRotation(Control);
	if (Player->IsCasting() || Player->IsDashing())
	{
		return;
	}
	const float Distance = Player->GetDistanceTo(TestBrainOf(Foe)->GetCombat());
	// (A foe whose own first skill reaches far shoots from where it stands; one that bites comes to him.)
	FBSSkillSpec FoeBite;
	const bool bFoeShoots = TestBrainOf(Foe)->GetCombat()->GetSkillInSlot(1, FoeBite) && FoeBite.Range > 600.f;
	// Carried too far from his ground: back to it before anything else (whatever fights him comes along). Not over an
	// edge: on 3 Dec 2026 (task skills-001) a level 10 knight and skirmisher, done with the lower camp's lookout north of
	// it, walked straight back to their ground over the ledge, dropped four metres and could not walk on from there; a
	// careful player fights where he stands rather than jump down.
	if (TestFight.bHasGround && AtHim.Num() > 0 && Strayed > (TestFight.bGoingBack ? 250.f : 600.f) && !bHold && !(bBlade && bFoeShoots)
		&& TestGroundAhead(Hero, ToGround, 160.f))
	{
		TestFight.bGoingBack = true;
		Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(ToGround.Rotation().Yaw));
		Hero->AddMovementInput(ToGround.GetSafeNormal(), 1.f);
		return;
	}
	TestFight.bGoingBack = false;
	// A person's fingers: a decision ten times a second.
	if (Now >= TestFight.NextThink)
	{
		TestFight.NextThink = Now + 0.1;
		// Slots 7 to 1: the race's ability, the tree's two (task skills-001), then the class's four.
		for (int32 Slot = 7; Slot >= 1; --Slot)
		{
			FBSSkillSpec Skill;
			if (!Player->GetSkillInSlot(Slot, Skill) || !Skill.bBuilt || !Player->IsSkillKnown(Skill.Id))
			{
				continue;
			}
			// A racial leap forward (Long Stride) is an escape: it would carry him past his foe into its camp.
			if (Skill.bRacial && Skill.MoveDistance > 0.f)
			{
				continue;
			}
			// A heal, a ward, a guard or a circle of calm only when hurt; a leap back only from something at arm's length
			// and onto ground; a ring only with something inside it; a fan of arrows only within its range.
			const bool bMends = (Skill.HealMax > 0.f && Skill.DamageMax <= 0.f) || Skill.Absorb > 0.f || Skill.HealPerSecond > 0.f || Skill.DamageTakenMultiplier > 0.f
				|| Skill.HealShareOfMax > 0.f || Skill.AbsorbShareOfMax > 0.f;
			if (bMends && Player->GetHealthShare() >= 0.6f)
			{
				continue;
			}
			if (Skill.MoveDistance != 0.f && (Distance > 300.f || !TestGroundAhead(Hero, ToFoe * (Skill.MoveDistance < 0.f ? -1.f : 1.f), FMath::Abs(Skill.MoveDistance))))
			{
				continue;
			}
			// A skill that carries him to his target (a charge, a dash through it) takes him into its camp: only at one
			// that fights him already, and that is near him or shoots from where it stands.
			if ((Skill.bCharge || Skill.bDashThrough) && !(AtHim.Contains(Foe) && (bFoeShoots || Distance < 450.f)))
			{
				continue;
			}
			// A dash through its target ends some metres behind it (Slip Step: six). A careful player does not go through
			// one whose camp-mates, not yet in the fight, stand behind it: on 30 Nov 2026 the level 6 skirmisher went
			// through the lower camp's chiseler, landed among the other two, had all three in one chain with no rest
			// between them and died, twice running.
			if (Skill.bDashThrough && !TestFight.bMayDie)
			{
				bool bLandsAmongOthers = false;
				for (const UBSCombatComponent* Unit : Near)
				{
					const AActor* Other = Unit->GetOwner();
					if (!Other || Other == Foe || Unit->IsDead() || !Unit->GetCreatureSpec() || AtHim.ContainsByPredicate([Other](const AActor* One) { return One == Other; }))
					{
						continue;
					}
					if (FVector::Dist2D(Unit->GetUnitLocation(), Foe->GetActorLocation()) <= 1600.f)
					{
						bLandsAmongOthers = true;
						break;
					}
				}
				if (bLandsAmongOthers)
				{
					continue;
				}
			}
			if ((Skill.Target == EBSSkillTarget::SelfArea && Distance > Skill.Radius * 0.8f) || (Skill.Target == EBSSkillTarget::Cone && Distance > Skill.Range))
			{
				continue;
			}
			// (Ready first: the look round for bystanders below is for a skill he could use now.) A player does not begin a
			// cast while a tell shows at him: the step out of it would break the cast, or the cast would hold him in the blow.
			// Nor a skill that carries him forward (a charge, a dash, a lunge): it takes him back into the blow he has
			// stepped out of (quests_beacon_tells, 9 Dec 2026: Shield Rush at Foreman Brugga in her Sledge Swing's tell).
			const bool bCarriesForward = Skill.bCharge || Skill.bDashThrough || Skill.MoveDistance > 0.f;
			if (Player->CanUseSkill(Slot) != EBSSkillResult::Started || ((Skill.CastTime > 0.f || bCarriesForward) && bTellAtHim))
			{
				continue;
			}
			// A skill that strikes more than its target (a fan of arrows, a shard that bursts, a ring) wakes whoever
			// stands in it: a careful player does not use it while it would strike one who does not fight him yet.
			// (The archer opened on the lower camp with Splitting Volley and had all three of it at once.)
			if (!TestFight.bMayDie && Skill.DamageMax > 0.f && (Skill.Target == EBSSkillTarget::Cone || Skill.Target == EBSSkillTarget::SelfArea || Skill.Radius > 0.f))
			{
				bool bWakes = false;
				for (const UBSCombatComponent* Unit : Near)
				{
					// (The one he goes for is no bystander: a lone one may be opened on with a ring or a burst.)
					AActor* Beast = Unit->GetOwner();
					if (!TestBrainOf(Beast) || Beast == Foe || Unit->IsDead() || AtHim.Contains(Beast))
					{
						continue;
					}
					const FVector At = Unit->GetUnitLocation();
					if (Skill.Target == EBSSkillTarget::Cone)
					{
						bWakes = FVector::Dist2D(At, Eye) <= Skill.Range + 150.f
							&& FVector::DotProduct((At - Eye).GetSafeNormal2D(), ToFoe) >= FMath::Cos(FMath::DegreesToRadians(FMath::Min(Skill.ConeDegrees * 0.5f + 10.f, 180.f)));
					}
					else
					{
						bWakes = FVector::Dist2D(At, Skill.Target == EBSSkillTarget::SelfArea ? Eye : Foe->GetActorLocation()) <= Skill.Radius + 150.f;
					}
					if (bWakes)
					{
						break;
					}
				}
				if (bWakes)
				{
					continue;
				}
			}
			if (Player->CanUseSkill(Slot) == EBSSkillResult::Started && Combat->UsePlayerSkill(Slot) == EBSSkillResult::Started)
			{
				++TestFight.Swings;
				return;
			}
		}
	}
	// Nothing to use from here: into the first skill's range (a bow from most of its range, a blade from arm's length).
	// One that shoots is closed with the same way: he walks at it until his own first skill reaches.
	const float Want = Range > 600.f ? Range * 0.8f : FMath::Min(Range * 0.7f, 170.f);
	// The one he pulled comes to him: with a blade he waits for it where he went from, a few steps back from its camp,
	// and does not follow it in among the others. One that shoots does not come: that one he must close with.
	const bool bComes = AtHim.Contains(Foe) && !bFoeShoots && !TestBrainOf(Foe)->IsWaiting() && bBlade;
	if (bComes && Distance > Want && Distance < 1500.f && Now - TestFight.FoeSince < 8.0)
	{
		if (TestFight.bPulling && Strayed > 120.f && bHold)
		{
			// A blow he has stepped out of is still to come, and his ground is where the one he pulled now stands: he
			// waits out of it. (Until piece 10 he walked back here, into the blow: the Sledge Swing that struck the hands.)
			if (Now >= TestFight.NextNote)
			{
				TestFight.NextNote = Now + 2.0;
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: he stays out of the blow still to come, %.0f cm from his ground, and does not walk back to it yet"), Strayed);
			}
		}
		else if (TestFight.bPulling && Strayed > 120.f)
		{
			Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(ToGround.Rotation().Yaw));
			Hero->AddMovementInput(ToGround.GetSafeNormal(), 1.f);
		}
		TestFight.StuckSince = Now;
		TestFight.HeadwayAt = Now;
		TestFight.HeadwayFrom = Distance;
		return;
	}
	if (Distance > Want && !bHold)
	{
		Hero->AddMovementInput(ToFoe, 1.f);
		// No nearer to it after three seconds of walking at it (a rock between them, or it backs off as fast as he
		// comes): with another at him he turns to that one and leaves this one for a while.
		if (Distance < TestFight.HeadwayFrom - 150.f)
		{
			TestFight.HeadwayFrom = Distance;
			TestFight.HeadwayAt = Now;
		}
		else if (Now - TestFight.HeadwayAt > 3.0)
		{
			TestFight.HeadwayAt = Now;
			TestFight.HeadwayFrom = Distance;
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFight: he comes no nearer to %s (at x=%.0f y=%.0f z=%.0f), %.0f cm away, in 3 s of walking at it; he stands at x=%.0f y=%.0f z=%.0f%s"), *TestBrainOf(Foe)->GetCombat()->GetUnitName(),
				Foe->GetActorLocation().X, Foe->GetActorLocation().Y, Foe->GetActorLocation().Z, Distance, Eye.X, Eye.Y, Eye.Z, AtHim.Num() > 1 ? TEXT("; he turns to another that is at him") : TEXT(""));
			if (AtHim.Num() > 1)
			{
				TestFight.Shunned = Foe;
				TestFight.ShunnedUntil = Now + 12.0;
			}
		}
		// Held by a rock or a wall on his way: after a while it fails the test.
		if (FVector::DistSquared2D(Eye, TestFight.StuckAt) > FMath::Square(150.0))
		{
			TestFight.StuckAt = Eye;
			TestFight.StuckSince = Now;
		}
		else if (Now - TestFight.StuckSince > 8.0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestFight: the hero cannot come at %s, %.0f cm away: he has stood at x=%.0f y=%.0f z=%.0f for 8 s (something is in the way)"), *TestBrainOf(Foe)->GetCombat()->GetUnitName(), Distance, Eye.X, Eye.Y, Eye.Z);
			StopTestFight(TEXT("held on his way"), true);
		}
	}
	else
	{
		TestFight.StuckSince = Now;
		TestFight.HeadwayAt = Now;
		TestFight.HeadwayFrom = Distance;
	}
}

bool UBSQuestSubsystem::StartTestWalk(FName ObjectId, int32 Point, float StopDistance)
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	const int32 Index = FindThing(ObjectId, Point);
	if (!Hero || !Things.IsValidIndex(Index))
	{
		return false;
	}
	WalkThing = Index;
	WalkStop = FMath::Max(StopDistance, 60.f);
	WalkStarted = Now;
	WalkFrom = Hero->GetActorLocation();
	WalkLast = WalkFrom;
	WalkLegs.Start(WalkFrom, Now);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestWalkTo: the hero sets off for %s #%d, %.0f cm away"), *ObjectId.ToString(), Point + 1, FVector::Dist2D(Things[Index].Pos, WalkFrom));
	return true;
}

void UBSQuestSubsystem::UpdateTestWalk(float DeltaTime)
{
	if (WalkThing == INDEX_NONE)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Hero || !Things.IsValidIndex(WalkThing))
	{
		WalkThing = INDEX_NONE;
		return;
	}
	const FBSQuestThing& Thing = Things[WalkThing];
	// Put somewhere else by the test (a jump no legs make in a frame): this order is over, or it would drag him off again.
	if (WalkLast.SizeSquared() > 0.0 && FVector::DistSquared2D(WalkLast, Hero->GetActorLocation()) > FMath::Square(1500.0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestWalkTo: the hero was put elsewhere before he reached %s #%d: the order ends"), *Thing.Id.ToString(), Thing.Point + 1);
		WalkThing = INDEX_NONE;
		return;
	}
	WalkLast = Hero->GetActorLocation();
	FVector At = Thing.Pos;
	ThingBodyAt(Thing, At);
	const FVector To(At.X - Hero->GetActorLocation().X, At.Y - Hero->GetActorLocation().Y, 0.0);
	const double Distance = To.Size();
	if (Distance <= WalkStop)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestWalkTo: the hero is %.0f cm from %s #%d after %.1f s and %.0f cm of the way"), Distance, *Thing.Id.ToString(), Thing.Point + 1, Now - WalkStarted,
			FVector::Dist2D(WalkFrom, Hero->GetActorLocation()));
		WalkThing = INDEX_NONE;
		return;
	}
	if (Now - WalkStarted > 120.0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestWalkTo: still %.0f cm from %s #%d after two minutes (x=%.0f y=%.0f): something is in the way"), Distance, *Thing.Id.ToString(), Thing.Point + 1,
			Hero->GetActorLocation().X, Hero->GetActorLocation().Y);
		WalkThing = INDEX_NONE;
		return;
	}
	const FVector Direction = WalkLegs.Way(Hero->GetActorLocation(), To / Distance, Now, DeltaTime, TEXT("BSQuestWalkTo"));
	const float Yaw = static_cast<float>(Direction.Rotation().Yaw);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->AddMovementInput(Direction, 1.f);
	FRotator Control = Controller->GetControlRotation();
	Control.Yaw = FMath::FixedTurn(Control.Yaw, Yaw, 200.f * DeltaTime);
	Controller->SetControlRotation(Control);
}
bool UBSQuestSubsystem::FindStandBeside(const FVector& At, float Distance, float PreferYaw, FVector& OutWhere, float& OutYaw) const
{
	const UWorld* World = GetWorld();
	OutYaw = PreferYaw;
	OutWhere = At - FRotator(0.f, PreferYaw, 0.f).Vector() * Distance;
	if (!World)
	{
		return false;
	}
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	const FCollisionQueryParams Params(TEXT("BSQuestStand"), false);
	static const float Turns[] = { 0.f, 180.f, 90.f, -90.f, 45.f, -45.f, 135.f, -135.f };
	for (const float Turn : Turns)
	{
		const float Yaw = FRotator::NormalizeAxis(PreferYaw + Turn);
		const FVector Spot = At - FRotator(0.f, Yaw, 0.f).Vector() * Distance;
		TArray<FHitResult> Hits;
		World->LineTraceMultiByObjectType(Hits, FVector(Spot.X, Spot.Y, 100000.0), FVector(Spot.X, Spot.Y, -100000.0), Statics, Params);
		// The surface nearest to the thing's own floor, as the people's ground is found under a roof.
		const FHitResult* Best = nullptr;
		for (const FHitResult& Hit : Hits)
		{
			if (!Best || FMath::Abs(Hit.ImpactPoint.Z - At.Z) < FMath::Abs(Best->ImpactPoint.Z - At.Z))
			{
				Best = &Hit;
			}
		}
		if (Turn == 0.f && Best)
		{
			OutWhere = Best->ImpactPoint;
		}
		// Level enough to stand on (the hero's walkable floor is 45 degrees), and not a ledge above or a drop below.
		if (Best && Best->ImpactNormal.Z >= 0.72 && FMath::Abs(Best->ImpactPoint.Z - At.Z) <= 200.0)
		{
			OutWhere = Best->ImpactPoint;
			OutYaw = Yaw;
			return true;
		}
	}
	return false;
}

bool UBSQuestSubsystem::FindLevelGroundNear(const FVector& At, float Radius, FVector& OutGround) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	const FCollisionQueryParams Params(TEXT("BSQuestLevel"), false);
	bool bFound = false;
	double Best = 0.0;
	for (float Ring = 100.f; Ring <= Radius; Ring += 100.f)
	{
		// Nothing on a further ring can be nearer than what is found already.
		if (bFound && Ring > Best)
		{
			break;
		}
		for (int32 Side = 0; Side < 16; ++Side)
		{
			const FVector Spot = At + FRotator(0.f, Side * 22.5f, 0.f).Vector() * Ring;
			TArray<FHitResult> Hits;
			World->LineTraceMultiByObjectType(Hits, FVector(Spot.X, Spot.Y, At.Z + 800.0), FVector(Spot.X, Spot.Y, At.Z - 800.0), Statics, Params);
			for (const FHitResult& Hit : Hits)
			{
				const double Distance = FVector::Dist(Hit.ImpactPoint, At);
				FVector Beside;
				float Yaw = 0.f;
				if (Hit.ImpactNormal.Z >= 0.85 && (!bFound || Distance < Best) && FindStandBeside(Hit.ImpactPoint, 140.f, 0.f, Beside, Yaw))
				{
					bFound = true;
					Best = Distance;
					OutGround = Hit.ImpactPoint;
				}
			}
		}
	}
	return bFound;
}

// ------------------------------------------------------------------------------------------------ a test's finger

void UBSQuestSubsystem::StartTestKeyInAir(FKey Key, float MinHeight, float Seconds)
{
	AirKey = Key;
	AirKeyHeight = MinHeight;
	AirKeyDeadline = Now + FMath::Max(Seconds, 0.1f);
	bAirKeyWaiting = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestKeyInAir: %s will be pressed the moment the hero is falling %.1f m or more over the ground (within %.1f s)"), *Key.ToString(), MinHeight / 100.f, Seconds);
}

void UBSQuestSubsystem::UpdateTestKey()
{
	if (!bAirKeyWaiting)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Hero || !FSlateApplication::IsInitialized())
	{
		return;
	}
	if (Now > AirKeyDeadline)
	{
		bAirKeyWaiting = false;
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestKeyInAir: %s NOT pressed: the hero was never falling %.1f m over the ground in time (he is at x=%.0f y=%.0f z=%.0f, falling=%d)"), *AirKey.ToString(),
			AirKeyHeight / 100.f, Hero->GetActorLocation().X, Hero->GetActorLocation().Y, Hero->GetActorLocation().Z, Hero->GetCharacterMovement()->IsFalling() ? 1 : 0);
		return;
	}
	if (!Hero->GetCharacterMovement()->IsFalling())
	{
		return;
	}
	// How high his feet are over whatever is under them.
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSQuestKeyInAir), false, Hero);
	FHitResult Hit;
	const bool bGround = World->LineTraceSingleByChannel(Hit, Feet, Feet - FVector(0.0, 0.0, 200000.0), ECC_Visibility, Params);
	const double Height = bGround ? Feet.Z - Hit.ImpactPoint.Z : 200000.0;
	if (Height < AirKeyHeight)
	{
		return;
	}
	bAirKeyWaiting = false;
	// The key itself, as the keyboard sends it: the game takes it on its next input tick (the interface's BSUIKey does the same).
	const uint32* KeyCode = nullptr;
	const uint32* CharCode = nullptr;
	FInputKeyManager::Get().GetCodesFromKey(AirKey, KeyCode, CharCode);
	const FKeyEvent Event(AirKey, FModifierKeysState(), 0, false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.ProcessKeyDownEvent(Event);
	Slate.ProcessKeyUpEvent(Event);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestKeyInAir: %s pressed and let go: the hero is falling %.1f m over the ground at x=%.0f y=%.0f z=%.0f"), *AirKey.ToString(), Height / 100.0,
		Hero->GetActorLocation().X, Hero->GetActorLocation().Y, Hero->GetActorLocation().Z);
}
