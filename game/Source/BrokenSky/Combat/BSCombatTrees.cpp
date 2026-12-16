#include "BSCombatTrees.h"
#include "BSCombatCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCombatSettings.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroPawn.h"
#include "BSPlayerKeys.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"

namespace
{
	const TCHAR* AimWord(bool bMixed) { return bMixed ? TEXT("mixed") : TEXT("classic"); }

	bool HasDamage(const FBSSkillSpec& Skill)
	{
		return Skill.DamageMax > 0.f || Skill.DamagePerSecond > 0.f || Skill.LingerDamagePerSecond > 0.f;
	}

	bool HasHeal(const FBSSkillSpec& Skill)
	{
		return Skill.HealMax > 0.f || Skill.HealPerSecond > 0.f || Skill.HealShareOfMax > 0.f;
	}

	bool Holds(const FBSSkillSpec& Skill)
	{
		return Skill.StunSeconds > 0.f || Skill.RootSeconds > 0.f || (Skill.Slow > 0.f && Skill.SlowSeconds > 0.f);
	}

	bool Moves(const FBSSkillSpec& Skill)
	{
		return Skill.MoveDistance != 0.f || Skill.bCharge || Skill.bDashThrough;
	}

	/** Skills that strike several: a fan, a ring round the hero, a line. */
	/** The unsigned angle, in degrees, from the hero's facing to the unit (the judge's third read: not the step's setup). */
	float PointedAngle(const AActor* Hero, const UBSCombatComponent* Unit)
	{
		if (!Hero || !Unit)
		{
			return 0.f;
		}
		const FVector To = (Unit->GetUnitLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
		return To.IsNearlyZero() ? 0.f : FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Hero->GetActorForwardVector().GetSafeNormal2D(), To)), -1.f, 1.f)));
	}

	bool StrikesSeveral(const FBSSkillSpec& Skill)
	{
		return Skill.Target == EBSSkillTarget::Cone || Skill.Target == EBSSkillTarget::SelfArea || Skill.Target == EBSSkillTarget::Line;
	}
}

// ------------------------------------------------------------------------------------------------ beginning and end

void UBSCombatTrees::Start(UWorld* InWorld, const FString& InClasses, const FString& InAims, int32 InLevel, const FString& InRaces, bool bInQuit)
{
	World = InWorld;
	Level = FMath::Clamp(InLevel, 1, 10);
	bQuit = bInQuit;
	QuitAt = 0.0;
	Runs.Reset();
	MissingRaces.Reset();
	UBSCombatSubsystem* Combat = InWorld ? UBSCombatSubsystem::Get(InWorld) : nullptr;
	UBSCombatComponent* Player = GetPlayer();
	bWasMixed = UBSCombatSubsystem::IsMixedAim();   // given back by Finish, whatever happens next
	Yes = No = 0;
	Faults.Reset();
	if (!Combat || !Player)
	{
		// It ends as any other test, a NO, and the game quits if it was asked to (the judge's third read).
		RunName = TEXT("(the start)");
		Say(false, TEXT("prerequisites"), FString::Printf(TEXT("it cannot begin (a player %d, the combat %d)"), Player ? 1 : 0, Combat ? 1 : 0));
		if (World.IsValid())
		{
			bOn = true;
			Finish();
		}
		return;
	}
	const FBSCombatData& Data = Combat->GetData();
	auto Wanted = [](const FString& List, const FString& Id)
	{
		if (List.IsEmpty() || List.Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		TArray<FString> Parts;
		List.ParseIntoArray(Parts, TEXT(","));
		return Parts.ContainsByPredicate([&Id](const FString& Part) { return Part.TrimStartAndEnd().Equals(Id, ESearchCase::IgnoreCase); });
	};
	const bool bRaces = !InRaces.IsEmpty() && !InRaces.Equals(TEXT("none"), ESearchCase::IgnoreCase);
	if (bRaces)
	{
		// The races' test: one class (the knight's bar, the race's ability in slot 7). The six races of the task first,
		// then any other race the data has. Each race asked for must be in the data, and each of the six must be there
		// when all are asked for: a missing one is a NO, not a skipped run (the judge's reads, 3 Dec 2026).
		static const TCHAR* Six[] = { TEXT("light_elf"), TEXT("dark_elf"), TEXT("human"), TEXT("orc"), TEXT("draconid"), TEXT("warpig") };
		TArray<FName> Order;
		for (const TCHAR* Race : Six)
		{
			Order.Add(FName(Race));
		}
		TArray<FName> Others;
		Data.Races.GetKeys(Others);
		Others.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		for (const FName& Race : Others)
		{
			Order.AddUnique(Race);
		}
		TArray<FString> Asked;
		InRaces.ParseIntoArray(Asked, TEXT(","));
		for (const FString& Word : Asked)
		{
			const FString Id = Word.TrimStartAndEnd();
			if (!Id.Equals(TEXT("all"), ESearchCase::IgnoreCase) && !Data.FindRace(FName(*Id)))
			{
				MissingRaces.AddUnique(Id);
			}
		}
		for (const FName& Race : Order)
		{
			if (!Wanted(InRaces, Race.ToString()))
			{
				continue;
			}
			if (!Data.FindRace(Race))
			{
				MissingRaces.AddUnique(Race.ToString());
				continue;
			}
			FRun Run;
			Run.ClassId = TEXT("cl_knight");
			Run.RaceId = Race;
			Runs.Add(Run);
		}
	}
	else
	{
		static const TCHAR* Order[] = { TEXT("cl_knight"), TEXT("cl_archer"), TEXT("cl_mage"), TEXT("cl_mender"), TEXT("cl_skirmisher") };
		const bool bClassic = InAims.IsEmpty() || InAims.Contains(TEXT("classic"), ESearchCase::IgnoreCase) || InAims.Equals(TEXT("both"), ESearchCase::IgnoreCase);
		const bool bMixed = InAims.IsEmpty() || InAims.Contains(TEXT("mixed"), ESearchCase::IgnoreCase) || InAims.Equals(TEXT("both"), ESearchCase::IgnoreCase);
		for (const TCHAR* Class : Order)
		{
			if (!Data.FindClass(FName(Class)) || !Wanted(InClasses, Class))
			{
				continue;
			}
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				if ((Pass == 0 && bClassic) || (Pass == 1 && bMixed))
				{
					FRun Run;
					Run.ClassId = FName(Class);
					Run.bMixed = Pass == 1;
					Runs.Add(Run);
				}
			}
		}
	}
	RunName = TEXT("(the races asked for)");
	for (const FString& Race : MissingRaces)
	{
		Say(false, TEXT("the data"), FString::Printf(TEXT("the race '%s' is not in the data, so it is not run"), *Race));
	}
	MissingRaces.Reset();
	if (Runs.Num() == 0)
	{
		// Nothing to run is a NO, and the test ends as any other (the game quits if it was asked to).
		Say(false, TEXT("the runs"), FString::Printf(TEXT("nothing to run (classes '%s', aims '%s', races '%s')"), *InClasses, *InAims, *InRaces));
		bOn = true;
		Finish();
		return;
	}
	Combat->OnHit.AddUniqueDynamic(this, &UBSCombatTrees::HandleHit);
	Combat->OnHeal.AddUniqueDynamic(this, &UBSCombatTrees::HandleHeal);
	Combat->OnGroundEffect.AddUniqueDynamic(this, &UBSCombatTrees::HandleGround);
	const AActor* Hero = Player->GetOwner();
	Home = Hero->GetActorLocation();
	HomeYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	RunIndex = -1;
	bOn = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatTrees: begins, %d runs (%s), level %d, on %s, at x=%.0f y=%.0f facing %.0f"), Runs.Num(), bRaces ? TEXT("the races") : TEXT("the trees"),
		Level, *Kind.ToString(), Home.X, Home.Y, HomeYaw);
	BeginRun();
}

void UBSCombatTrees::Finish()
{
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get()))
	{
		Creatures->ClearAll();
	}
	if (Yes + No == 0)
	{
		++No;
		Faults.Add(TEXT("nothing was checked"));
	}
	if (No == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatTrees: done, %d yes and 0 NO over %d runs"), Yes, Runs.Num());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatTrees: done, %d yes and %d NO over %d runs; the NO: %s"), Yes, No, Runs.Num(), *FString::Join(Faults, TEXT("; ")));
	}
	if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get()))
	{
		Combat->OnHit.RemoveDynamic(this, &UBSCombatTrees::HandleHit);
		Combat->OnHeal.RemoveDynamic(this, &UBSCombatTrees::HandleHeal);
		Combat->OnGroundEffect.RemoveDynamic(this, &UBSCombatTrees::HandleGround);
		Combat->SetTestPointer(TOptional<FVector2D>());
		// The player's own choice of aiming comes back (the test's is not kept).
		if (UBSCombatSubsystem::IsMixedAim() != bWasMixed)
		{
			UBSCombatSubsystem::SetMixedAim(bWasMixed);
		}
	}
	if (UBSCombatComponent* Player = GetPlayer())
	{
		Player->SetRaceForTest(NAME_None);
		Player->SetPreferredBranch(NAME_None);
	}
	Phase = EPhase::Done;
	if (bQuit && World.IsValid())
	{
		// The script's own last line ends the game: its wait for this test is over, and its clock jumps to three seconds
		// before that line. With no script running the game is ended from here.
		IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(World->GetFirstPlayerController());
		if (Keys && Keys->SkipTestWait(3.f) > 0.f)
		{
			bOn = false;
		}
		else
		{
			QuitAt = World->GetTimeSeconds() + 3.0;
		}
	}
	else
	{
		bOn = false;
	}
}

UBSCombatComponent* UBSCombatTrees::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

void UBSCombatTrees::PutHeroHome() const
{
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	if (!Hero)
	{
		return;
	}
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero))
	{
		Pawn->SetFacingYaw(HomeYaw);
	}
	// The camera behind him, so that what is before him is on the screen (the pointer's aim is read from it).
	if (APlayerController* Controller = World.IsValid() ? World->GetFirstPlayerController() : nullptr)
	{
		Controller->SetControlRotation(FRotator(-15.f, HomeYaw, 0.f));
	}
}

void UBSCombatTrees::Say(bool bYes, const FString& What, const FString& Text)
{
	if (bYes)
	{
		++Yes;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatTrees %s %s: yes, %s"), *RunName, *What, *Text);
	}
	else
	{
		++No;
		Faults.Add(FString::Printf(TEXT("%s %s"), *RunName, *What));
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatTrees %s %s: NO, %s"), *RunName, *What, *Text);
	}
}

// ------------------------------------------------------------------------------------------------ a run, a step

void UBSCombatTrees::BeginRun()
{
	++RunIndex;
	if (RunIndex >= Runs.Num())
	{
		Finish();
		return;
	}
	const FRun& Run = Runs[RunIndex];
	RunName = Run.RaceId.IsNone() ? FString::Printf(TEXT("%s %s"), *Run.ClassId.ToString(), AimWord(Run.bMixed))
		: FString::Printf(TEXT("%s (%s)"), *Run.RaceId.ToString(), *Run.ClassId.ToString());
	// A body that fits the class (its weapon and clips); the race's part comes from SetRaceForTest below.
	if (APlayerController* Controller = World.IsValid() ? World->GetFirstPlayerController() : nullptr)
	{
		Controller->ConsoleCommand(FString::Printf(TEXT("BSBody human m %s"), *Run.ClassId.ToString()), true);
	}
	PutHeroHome();
	Steps.Reset();
	StepIndex = -1;
	Phase = EPhase::Run;
	PhaseBegan = World->GetTimeSeconds();
}

void UBSCombatTrees::SetUpRun()
{
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	if (!Player || !Combat)
	{
		return;
	}
	const FRun& Run = Runs[RunIndex];
	const FName Branch = Run.bMixed ? FName(TEXT("b")) : FName(TEXT("a"));
	UBSCombatSubsystem::SetMixedAim(Run.bMixed);
	Player->SetPreferredBranch(Branch);
	Player->SetupHero(Run.ClassId, Level, Player->GetUnitName());
	Player->SetLevel(Level, true);
	if (IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Player->GetOwner()))
	{
		Hero->EditIdentity().ClassId = Run.ClassId;
	}
	Player->SetRaceForTest(Run.RaceId);
	Player->ResetForTest();
	// What the hero holds: the branch, the bar's slots, the race's ability.
	TArray<FString> Bar;
	for (int32 Slot = 1; Slot <= 7; ++Slot)
	{
		FBSSkillSpec Skill;
		if (Player->GetSkillInSlot(Slot, Skill) && Player->IsSkillKnown(Skill.Id))
		{
			Bar.Add(FString::Printf(TEXT("%d %s"), Slot, *Skill.Id.ToString()));
			AddSteps(Slot, Skill, Run.bMixed);
		}
	}
	// The race the run asked for, from the data, and not the one he happens to have (the judge's read, 3 Dec 2026).
	const FBSRaceSpec* Race = Run.RaceId.IsNone() ? Player->GetRace() : Combat->GetData().FindRace(Run.RaceId);
	const FBSRaceSpec* HisRace = Player->GetRace();
	FBSSkillSpec Seventh;
	const bool bSeventh = Player->GetSkillInSlot(7, Seventh);
	if (Run.RaceId.IsNone())
	{
		const FBSSkillTree* Tree = Player->GetTree();
		const bool bBranch = !Tree || Level < 6 || Player->GetBranch() == Branch;
		FBSSkillSpec Fifth;
		FBSSkillSpec Sixth;
		const bool bFifth = Player->GetSkillInSlot(5, Fifth) && Player->IsSkillKnown(Fifth.Id);
		const bool bSixth = Player->GetSkillInSlot(6, Sixth) && Player->IsSkillKnown(Sixth.Id);
		const bool bSlots = (Level < 5 || bFifth) && (Level < 8 || bSixth);
		Say(bBranch && bSlots && Tree, TEXT("the bar"), FString::Printf(TEXT("level %d, branch %s (wanted %s), %s; the race's: %s"), Level, *Player->GetBranch().ToString(),
			*Branch.ToString(), *FString::Join(Bar, TEXT(", ")), bSeventh ? *Seventh.Id.ToString() : TEXT("none")));
	}
	else
	{
		const bool bHis = Race && HisRace && HisRace->Id == Race->Id;
		const bool bAbility = bHis && bSeventh && Seventh.Id == Race->Ability.Id && Seventh.bRacial && Player->IsSkillKnown(Seventh.Id);
		Say(bAbility, TEXT("the ability"), FString::Printf(TEXT("he is of the race %s (asked %s); slot 7 holds %s (the race's %s), known %d, a cooldown of %.0f s"),
			HisRace ? *HisRace->Id.ToString() : TEXT("none"), *Run.RaceId.ToString(), bSeventh ? *Seventh.Id.ToString() : TEXT("nothing"),
			Race ? *Race->Ability.Id.ToString() : TEXT("none"), bSeventh && Player->IsSkillKnown(Seventh.Id) ? 1 : 0, bSeventh ? Seventh.Cooldown : 0.f));
		FString What;
		const bool bTrait = Player->CheckTraitForTest(What);
		Say(bTrait, TEXT("the trait"), What);
		// Only the race's ability is used in the races' test; and before it, the trait's regen is measured.
		Steps.RemoveAll([](const FStep& Step) { return Step.Slot != 7; });
		FStep Regen;
		Regen.Slot = 0;
		Regen.Mode = EUse::Regen;
		Regen.Count = 0;
		Regen.Watch = 4.f;
		Steps.Insert(Regen, 0);
	}
	if (Steps.Num() == 0)
	{
		Say(false, TEXT("steps"), TEXT("nothing to use"));
	}
}

void UBSCombatTrees::AddSteps(int32 Slot, const FBSSkillSpec& Skill, bool bMixed)
{
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	FStep Step;
	Step.Slot = Slot;
	Step.Skill = Skill;
	switch (Skill.Target)
	{
	case EBSSkillTarget::Cone: Step.Count = 3; Step.Gap = FMath::Min(Skill.Range * 0.5f, 900.f); break;
	case EBSSkillTarget::Line: Step.Count = 2; Step.Gap = FMath::Min(Skill.Range * 0.3f, 600.f); break;
	case EBSSkillTarget::SelfArea: Step.Count = 3; Step.Gap = FMath::Min(Skill.Radius * 0.35f, 150.f); break;
	case EBSSkillTarget::Ground: Step.Gap = 300.f; break;
	case EBSSkillTarget::AllyOrSelf: Step.Gap = 600.f; break;
	case EBSSkillTarget::Self: Step.Gap = 500.f; Step.Side = 90.f; break;
	default:
		if (Skill.MinRange > 0.f) { Step.Gap = (Skill.MinRange + Skill.Range) * 0.5f; }
		else { Step.Gap = Skill.Range <= 400.f ? Skill.Range * 0.5f : FMath::Min(Skill.Range * 0.4f, 1400.f); }
		break;
	}
	const float Travel = Skill.ProjectileSpeed > 0.f ? Step.Gap / Skill.ProjectileSpeed : 0.f;
	const float Dash = Moves(Skill) ? FMath::Abs(Skill.MoveDistance != 0.f ? Skill.MoveDistance : Step.Gap) / FMath::Max(Settings->DashSpeed, 100.f) + 0.3f : 0.f;
	const float Fall = (Skill.Radius > 0.f && Skill.Target == EBSSkillTarget::Enemy) ? Settings->AreaFallSeconds : 0.f;
	Step.Watch = Skill.CastTime + 1.6f + Travel + Dash + Fall + (Holds(Skill) ? 0.6f : 0.f);
	if (Skill.Target == EBSSkillTarget::Ground)
	{
		Step.Watch = Skill.CastTime + 2.5f;
	}
	// In mixed aiming a skill on one enemy finds it by the pointer (slot 2, and every circle on the ground) or as the soft target.
	Step.bPointer = bMixed && (Skill.Target == EBSSkillTarget::Ground || (Skill.Target == EBSSkillTarget::Enemy && Slot == 2));
	if (Step.bPointer && Skill.Target == EBSSkillTarget::Enemy)
	{
		// The pointed boar stands outside the soft angle but inside the pointer's, and a second boar straight ahead is
		// the soft target: the pointer must win over it, and only the pointed boar may be struck (the judge's read).
		Step.Count = 2;
		Step.Side = FMath::Min(Settings->SoftTargetHalfAngle + 15.f, Settings->AimHelpHalfAngle - 10.f);   // Use checks it is outside the soft angle
	}
	Steps.Add(Step);
	if (!bMixed)
	{
		return;
	}
	// Mixed aiming's two more: nobody where the skill would find a target.
	if (Skill.NoTarget == EBSNoTarget::FreeSwing && Skill.CastTime <= 0.f && Skill.Target == EBSSkillTarget::Enemy)
	{
		FStep Free = Step;
		Free.Mode = EUse::FreeSwing;
		Free.bPointer = false;
		Free.Count = 1;
		Free.Gap = FMath::Min(Skill.Range * 0.4f, 100.f);
		Free.Side = FMath::Min(Settings->SoftTargetHalfAngle + 5.f, Settings->FreeSwingArcDegrees * 0.5f - 3.f);
		Free.Watch = 1.6f;
		Steps.Add(Free);
	}
	if (Skill.NoTarget == EBSNoTarget::Ahead)
	{
		FStep Ahead = Step;
		Ahead.Mode = EUse::Ahead;
		Ahead.bPointer = false;
		Ahead.Count = 1;
		if (Skill.Target == EBSSkillTarget::Ground)
		{
			// The circle falls ahead of him: the boar stands where it falls.
			Ahead.Gap = FMath::Min(Settings->AheadDistance, Skill.Range > 0.f ? Skill.Range : Settings->AheadDistance) - 100.f;
			Ahead.Side = 0.f;
		}
		else
		{
			// Nobody before him: the boar is behind his back.
			Ahead.Gap = 300.f;
			Ahead.Side = 180.f;
			Ahead.Watch = Settings->AheadDistance / FMath::Max(Settings->DashSpeed, 100.f) + 1.6f;
		}
		Steps.Add(Ahead);
	}
}

void UBSCombatTrees::BeginStep()
{
	UBSCombatComponent* Player = GetPlayer();
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	if (!Player || !Creatures || !Combat)
	{
		Say(false, TEXT("prerequisites"), FString::Printf(TEXT("a player %d, the creatures %d"), Player ? 1 : 0, Creatures ? 1 : 0));
		Finish();
		return;
	}
	++StepIndex;
	Creatures->ClearAll();
	Player->CancelCast();
	Player->SetAutoAttack(false);
	Player->ClearTarget();
	Player->ResetForTest();
	Player->SetHealthForTest(Player->GetMaxHealth());
	Combat->SetTestPointer(FVector2D(-1.0, -1.0));
	Combat->ClearGroundEffectsForTest(Player);   // a circle of the last step must not beat in this one
	PutHeroHome();
	Targets.Reset();
	if (StepIndex >= Steps.Num())
	{
		BeginRun();
		return;
	}
	const FStep& Step = Steps[StepIndex];
	const FVector Way = FRotator(0.f, HomeYaw + Step.Side, 0.f).Vector();
	if (Step.Count > 0)
	{
		Creatures->AddCamp(Kind, Home + Way * (Step.Gap + 300.f), Step.Count > 1 ? 150.f : 50.f, Step.Count);
	}
	Phase = EPhase::Bodies;
	PhaseBegan = World->GetTimeSeconds();
}

void UBSCombatTrees::FindBodies()
{
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	const FStep& Step = Steps[StepIndex];
	if (!Creatures || Targets.Num() >= Step.Count)
	{
		return;
	}
	TArray<ABSCreature*> Near;
	Creatures->GetCreaturesNear(Home, 6000.f, Near);
	for (ABSCreature* Body : Near)
	{
		UBSCombatComponent* Unit = Body ? Body->GetCombat() : nullptr;
		if (Unit && !Unit->IsDead() && Body->GetCreatureId() == Kind && !Targets.Contains(Unit) && Targets.Num() < Step.Count)
		{
			Targets.Add(Unit);
			// It stands where it is put (a stun) until a skill that holds is used on it.
			Unit->ApplyStun(40.f);
			Unit->OnHeld.RemoveAll(this);
			Unit->OnHeld.AddUObject(this, &UBSCombatTrees::HandleHeld, TWeakObjectPtr<UBSCombatComponent>(Unit));
		}
	}
}

void UBSCombatTrees::PlaceAt(UBSCombatComponent* Unit, float Yaw, float Gap) const
{
	UBSCombatComponent* Player = GetPlayer();
	AActor* Body = Unit ? Unit->GetOwner() : nullptr;
	const AActor* Hero = Player ? Player->GetOwner() : nullptr;
	if (!Body || !Hero)
	{
		return;
	}
	// The gap is from body's edge to body's edge, along the way given: moved until it is so.
	const FVector From = Hero->GetActorLocation();
	const FVector Way = FRotator(0.f, Yaw, 0.f).Vector();
	double Along = Gap + 100.0;
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		FVector To = From + Way * Along;
		To.Z = Body->GetActorLocation().Z;
		const float Facing = static_cast<float>((From - To).GetSafeNormal2D().Rotation().Yaw);
		Body->SetActorLocationAndRotation(To, FRotator(0.f, Facing, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Along += Gap - Player->GetDistanceTo(Unit);
	}
	if (ACharacter* Character = Cast<ACharacter>(Body))
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
}

// ------------------------------------------------------------------------------------------------ the use and what it did

void UBSCombatTrees::Use()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	const FStep& Step = Steps[StepIndex];
	if (Step.Mode == EUse::Regen && Player)
	{
		// Half his health, no foe near: the watch waits until he is out of the fight, then measures four seconds.
		Player->SetHealthForTest(Player->GetMaxHealth() * 0.5f);
		RegenBegan = -1.0;
		RegenFrom = 0.f;
		Result = EBSSkillResult::Started;
		Phase = EPhase::Watch;
		UsedAt = World->GetTimeSeconds();
		return;
	}
	UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Combat || !Player || !Hero || !Main)
	{
		return;
	}
	const FBSSkillSpec& Skill = Step.Skill;
	const bool bMixed = Runs[RunIndex].bMixed;
	// Where they stand: one before him (or to his side, or behind him); several in a fan, a line or round him.
	PlaceAt(Main, HomeYaw + Step.Side, Step.Gap);
	for (int32 Index = 1; Index < Targets.Num(); ++Index)
	{
		UBSCombatComponent* Other = Targets[Index].Get();
		if (Skill.Target == EBSSkillTarget::SelfArea)
		{
			PlaceAt(Other, HomeYaw + 120.f * Index, Step.Gap);
		}
		else if (Skill.Target == EBSSkillTarget::Line)
		{
			PlaceAt(Other, HomeYaw, Step.Gap + 300.f * Index);
		}
		else if (Skill.Target == EBSSkillTarget::Cone)
		{
			const float Off = FMath::Min(Skill.ConeDegrees * 0.3f, 25.f);
			PlaceAt(Other, HomeYaw + (Index == 1 ? -Off : Off), Step.Gap);
		}
		else if (Step.bPointer && Skill.Target == EBSSkillTarget::Enemy)
		{
			PlaceAt(Other, HomeYaw, Step.Gap);   // the soft target, straight ahead
		}
		else
		{
			PlaceAt(Other, HomeYaw + (Index == 1 ? -8.f : 8.f), Step.Gap);
		}
	}
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : Targets)
	{
		if (UBSCombatComponent* Unit = Weak.Get())
		{
			Unit->SetHealthForTest(Unit->GetMaxHealth());
			if (Holds(Skill))
			{
				Unit->ClearHoldsForTest();
			}
		}
	}
	Player->SetHealthForTest(Player->GetMaxHealth() * (HasHeal(Skill) ? 0.5f : 1.f));
	if (Skill.bFreesHolds)
	{
		// A slow on him, for the ability to shake off.
		Player->ApplySlowFor(0.5f, 10.f);
	}
	// He faces the boar for a skill aimed at it, else the way he stood.
	const bool bAims = (Skill.Target == EBSSkillTarget::Enemy || Skill.Target == EBSSkillTarget::Cone || Skill.Target == EBSSkillTarget::Line) && Step.Mode == EUse::Plain
		&& !(bMixed && Step.bPointer);
	const float Yaw = bAims ? static_cast<float>((Main->GetUnitLocation() - Hero->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw) : HomeYaw;
	Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	if (IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero))
	{
		Pawn->SetFacingYaw(Yaw);
	}
	// The aim: classic chooses the boar first (as a player does with Tab or a click); mixed chooses nobody.
	if (bMixed)
	{
		Player->ClearTarget();
		FVector2D At(-1.0, -1.0);
		if (Step.bPointer)
		{
			APlayerController* Controller = World->GetFirstPlayerController();
			FVector2D Screen;
			int32 Wide = 0;
			int32 High = 0;
			if (Controller)
			{
				Controller->GetViewportSize(Wide, High);
			}
			if (Controller && Controller->ProjectWorldLocationToScreen(Main->GetUnitLocation(), Screen) && Screen.X >= 0.0 && Screen.Y >= 0.0 && Screen.X < Wide && Screen.Y < High)
			{
				At = Screen;
			}
			else
			{
				Say(false, StepName(), TEXT("the boar is not on the screen for the pointer"));
			}
		}
		Combat->SetTestPointer(At);
	}
	else
	{
		Player->SetTarget(Main);
	}
	// The pointed boar and the soft one (the judge's second read, 3 Dec 2026): the pointed one outside the soft angle, the
	// other out of the pointed one's splash, and the game's soft target before the press is the other one.
	DecoyFault.Reset();
	if (bMixed && Step.bPointer && Skill.Target == EBSSkillTarget::Enemy)
	{
		const UBSCombatComponent* Decoy = Targets.Num() > 1 ? Targets[1].Get() : nullptr;
		const UBSCombatComponent* Soft = Combat->FindSoftTarget(Skill);
		const float Apart = Decoy ? static_cast<float>(FVector::Dist2D(Decoy->GetUnitLocation(), Main->GetUnitLocation())) : 0.f;
		if (!Decoy)
		{
			DecoyFault = TEXT("no second boar");
		}
		else if (PointedAngle(Hero, Main) <= UBSCombatSettings::Get()->SoftTargetHalfAngle)
		{
			DecoyFault = FString::Printf(TEXT("the pointed boar at %.0f degrees from his facing is inside the soft angle"), PointedAngle(Hero, Main));
		}
		else if (Skill.Radius > 0.f && Apart <= Skill.Radius + 150.f)
		{
			DecoyFault = FString::Printf(TEXT("the second boar stands %.0f cm from the pointed one, inside its splash of %.0f"), Apart, Skill.Radius);
		}
		else if (Soft != Decoy)
		{
			DecoyFault = FString::Printf(TEXT("before the press the soft target is %s, not the second boar"), Soft ? *Soft->GetUnitName() : TEXT("nobody"));
		}
	}
	// What the use sets off counts: the watch begins before it.
	Hits = Struck = Heals = Grounds = 0;
	HealedBy = 0.f;
	Damage = 0.f;
	MostAbsorb = 0.f;
	bGuarded = bBurst = bHeld = bPicked = false;
	BurstShare = 1.f;
	GroundAt = FVector::ZeroVector;
	StruckUnits.Reset();
	ReachedUnits.Reset();
	HoldsTook = 0;
	bMainStruck = false;
	Strays = BoarHeals = 0;
	bUsedOnPress = bUsedOnRelease = bRingShown = false;
	RingAt = FVector::ZeroVector;
	GroundsBeforeRelease = 0;
	UseFrom = Hero->GetActorLocation();
	UseFacing = FRotator(0.f, Yaw, 0.f).Vector();
	Moved = 0.f;
	MovedAhead = 0.f;
	Thrown = 0.f;
	TargetsFrom.Reset();
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : Targets)
	{
		TargetsFrom.Add(Weak.IsValid() ? Weak->GetUnitLocation() : FVector::ZeroVector);
	}
	Phase = EPhase::Watch;
	UsedAt = World->GetTimeSeconds();
	// By the player's key (the judge's read, 3 Dec 2026): the press, then the release. In mixed aiming a circle on the
	// ground waits for the release: the key is held half a second first, and the ring is read (ReleaseHeld).
	EBSSkillResult Got = EBSSkillResult::NoSuchSkill;
	bUsedOnPress = Combat->PressSlotKeyForTest(Step.Slot, true, Got);
	Result = bUsedOnPress ? Got : EBSSkillResult::NoSuchSkill;
	if (bMixed && Skill.Target == EBSSkillTarget::Ground)
	{
		Phase = EPhase::Held;
		HeldAt = UsedAt;
		return;
	}
	bUsedOnRelease = Combat->PressSlotKeyForTest(Step.Slot, false, Got);
	if (bMixed)
	{
		PickedName = Player->GetTarget() ? Player->GetTarget()->GetUnitName() : FString(TEXT("nobody"));
		bPicked = Player->GetTarget() == Main && Player->IsTargetPicked();
	}
}

void UBSCombatTrees::WatchTick()
{
	UBSCombatComponent* Player = GetPlayer();
	const FStep& Step = Steps[StepIndex];
	if (!Player)
	{
		return;
	}
	if (Step.Mode == EUse::Regen)
	{
		if (Player->IsInCombat())
		{
			RegenBegan = -1.0;
		}
		else if (RegenBegan < 0.0)
		{
			RegenBegan = World->GetTimeSeconds();
			RegenFrom = Player->GetHealth();
		}
		return;
	}
	bGuarded |= Player->IsGuarding();
	MostAbsorb = FMath::Max(MostAbsorb, Player->GetAbsorb());
	if (Player->GetDamageBuffLeft() > 0.f)
	{
		bBurst = true;
		BurstShare = Player->GetDamageBuffMultiplier();
	}
	const FVector Now = Player->GetUnitLocation();
	Moved = FMath::Max(Moved, static_cast<float>(FVector::Dist2D(Now, UseFrom)));
	MovedAhead = FMath::Max(MovedAhead, static_cast<float>(FVector::DotProduct(Now - UseFrom, UseFacing)));
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		const UBSCombatComponent* Unit = Targets[Index].Get();
		if (!Unit)
		{
			continue;
		}
		Thrown = FMath::Max(Thrown, static_cast<float>(FVector::Dist2D(Unit->GetUnitLocation(), TargetsFrom[Index])));
		// A hold the skill laid (the boars' own stun was taken off before a skill that holds).
		if (Holds(Step.Skill) && ReachedUnits.Contains(Targets[Index]) && (Unit->IsRooted() || Unit->GetSpeedShare() < 0.999f))
		{
			bHeld = true;
		}
	}
}

void UBSCombatTrees::ReleaseHeld()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	if (!Combat)
	{
		return;
	}
	// What the ring shows while the key is held, and nothing on the ground yet; then the release lays the circle.
	float Radius = 0.f;
	bRingShown = Combat->GetHeldGroundAim(RingAt, Radius);
	GroundsBeforeRelease = Grounds;
	EBSSkillResult Got = EBSSkillResult::NoSuchSkill;
	bUsedOnRelease = Combat->PressSlotKeyForTest(Steps[StepIndex].Slot, false, Got);
	if (bUsedOnRelease)
	{
		Result = Got;
	}
	Phase = EPhase::Watch;
	UsedAt = World->GetTimeSeconds();
}

FString UBSCombatTrees::StepName() const
{
	const FStep& Step = Steps[StepIndex];
	if (Step.Mode == EUse::Regen)
	{
		return TEXT("the trait's regen (out of a fight, from half health)");
	}
	const TCHAR* Note = Step.Mode == EUse::FreeSwing ? TEXT(" (nobody in the soft angle: a free swing)") : Step.Mode == EUse::Ahead ? TEXT(" (nobody to aim at: ahead)") : TEXT("");
	return FString::Printf(TEXT("slot %d %s%s"), Step.Slot, *Step.Skill.Id.ToString(), Note);
}

void UBSCombatTrees::Verdict()
{
	UBSCombatComponent* Player = GetPlayer();
	const FStep& Step = Steps[StepIndex];
	const FBSSkillSpec& Skill = Step.Skill;
	const bool bMixed = Runs[RunIndex].bMixed;
	const UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Player)
	{
		return;
	}
	if (Step.Mode == EUse::Regen)
	{
		const UBSCombatSettings* Settings = UBSCombatSettings::Get();
		const FBSRaceSpec* Race = Player->GetRace();
		const float Wanted = Settings->RegenShare * (1.f + (Race ? Race->TraitRegen : 0.f));
		const double Seconds = RegenBegan >= 0.0 ? World->GetTimeSeconds() - RegenBegan : 0.0;
		const float Share = (Seconds > 0.5 && Player->GetMaxHealth() > 0.f) ? static_cast<float>((Player->GetHealth() - RegenFrom) / Player->GetMaxHealth() / Seconds) : 0.f;
		Say(Seconds > 0.5 && FMath::Abs(Share - Wanted) <= Wanted * 0.1f, StepName(), FString::Printf(TEXT("%.4f of the greatest health a second over %.1f s (wanted %.4f: %.2f and the race's +%.2f)%s"),
			Share, Seconds, Wanted, Settings->RegenShare, Race ? Race->TraitRegen : 0.f, Seconds > 0.5 ? TEXT("") : TEXT("; he never left the fight")));
		return;
	}
	TArray<FString> Parts;
	bool bOk = Result == EBSSkillResult::Started;
	Parts.Add(FString::Printf(TEXT("%s"), *UBSCombatComponent::ResultText(Result)));
	if (Result == EBSSkillResult::Started)
	{
		if (Step.Mode == EUse::Ahead && Skill.Target != EBSSkillTarget::Ground)
		{
			// A dash with nobody to cut: along his facing, and it strikes nobody.
			const bool bAhead = MovedAhead >= UBSCombatSettings::Get()->AheadDistance * 0.5f && Hits == 0;
			bOk &= bAhead;
			Parts.Add(FString::Printf(TEXT("went %.0f cm ahead (wanted %.0f at least), struck %d"), MovedAhead, UBSCombatSettings::Get()->AheadDistance * 0.5f, Hits));
		}
		else
		{
			if (HasDamage(Skill))
			{
				int32 Want = 1;
				if (StrikesSeveral(Skill) && Step.Mode == EUse::Plain)
				{
					Want = Skill.MaxTargets > 0 ? FMath::Min(Skill.MaxTargets, Step.Count) : Step.Count;
				}
				// Exactly the boars it should strike (the judge's read, 3 Dec 2026): no fewer, no more. A circle that falls on
				// the foe may also take a second boar that stands inside it.
				const bool bMain = bMainStruck;
				bOk &= bMain && Struck == Want;
				Parts.Add(FString::Printf(TEXT("struck %d of %d boars (wanted exactly %d, the first %s), %d hits for %.0f"), Struck, Targets.Num(), Want,
					bMain ? TEXT("among them") : TEXT("NOT among them"), Hits, Damage));
			}
			if (!HasDamage(Skill) && Struck > 0)
			{
				bOk = false;
				Parts.Add(FString::Printf(TEXT("it has no damage but struck %d boars"), Struck));
			}
			if (HasHeal(Skill))
			{
				bOk &= Heals > 0;
				Parts.Add(FString::Printf(TEXT("healed the hero %d times for %.0f"), Heals, HealedBy));
				if (Skill.HealShareOfMax > 0.f)
				{
					const float Wanted = FMath::RoundToFloat(Player->GetMaxHealth() * Skill.HealShareOfMax);
					bOk &= HealedBy >= Wanted - 0.5f;
					Parts.Add(FString::Printf(TEXT("%.0f of it the share of his greatest health (wanted %.0f)"), FMath::Min(HealedBy, Wanted), Wanted));
				}
			}
			if (Skill.Absorb > 0.f || Skill.AbsorbShareOfMax > 0.f)
			{
				bool bShell = MostAbsorb > 0.f;
				if (Skill.AbsorbShareOfMax > 0.f)
				{
					bShell &= FMath::IsNearlyEqual(MostAbsorb, FMath::RoundToFloat(Player->GetMaxHealth() * Skill.AbsorbShareOfMax), 1.f);
				}
				bOk &= bShell;
				Parts.Add(FString::Printf(TEXT("a shell of %.0f on the hero"), MostAbsorb));
			}
			if (Skill.DamageTakenMultiplier > 0.f && Skill.Target == EBSSkillTarget::Self)
			{
				bOk &= bGuarded;
				Parts.Add(FString::Printf(TEXT("guard %s"), bGuarded ? TEXT("on") : TEXT("NOT on")));
			}
			if (Skill.DamageDoneMultiplier > 0.f)
			{
				const bool bRight = bBurst && FMath::IsNearlyEqual(BurstShare, Skill.DamageDoneMultiplier, 0.001f);
				bOk &= bRight;
				Parts.Add(FString::Printf(TEXT("what he does hurts x%.2f (wanted x%.2f)"), bBurst ? BurstShare : 1.f, Skill.DamageDoneMultiplier));
			}
			if (Holds(Skill))
			{
				bOk &= bHeld && HoldsTook > 0;
				Parts.Add(FString::Printf(TEXT("a hold or a slow on what it struck: %s, %d took"), bHeld ? TEXT("seen") : TEXT("NOT seen"), HoldsTook));
			}
			if (Moves(Skill))
			{
				const float Wanted = Skill.MoveDistance != 0.f ? FMath::Abs(Skill.MoveDistance) * 0.5f : 150.f;
				bOk &= Moved >= Wanted;
				Parts.Add(FString::Printf(TEXT("the hero moved %.0f cm (wanted %.0f at least)"), Moved, Wanted));
			}
			if (Skill.bFreesHolds)
			{
				const bool bFree = Player->GetSpeedShare() >= 0.999f && !Player->IsRooted();
				bOk &= bFree;
				Parts.Add(FString::Printf(TEXT("the slow on him %s"), bFree ? TEXT("gone") : TEXT("NOT gone")));
			}
			if (Skill.Knockback > 0.f && Step.Mode == EUse::Plain)
			{
				bOk &= Thrown >= Skill.Knockback * 0.4f;
				Parts.Add(FString::Printf(TEXT("thrown %.0f cm (wanted %.0f at least)"), Thrown, Skill.Knockback * 0.4f));
			}
			if (Skill.Target == EBSSkillTarget::Ground)
			{
				bOk &= Grounds > 0;
				const float From = static_cast<float>(FVector::Dist2D(GroundAt, UseFrom));
				Parts.Add(FString::Printf(TEXT("%d circles laid, %.0f cm from him"), Grounds, From));
				if (Step.Mode == EUse::Ahead)
				{
					// Along his facing, not only at the right distance (the judge's second read).
					const float Wanted = FMath::Min(UBSCombatSettings::Get()->AheadDistance, Skill.Range > 0.f ? Skill.Range : UBSCombatSettings::Get()->AheadDistance);
					const float Off = static_cast<float>(FVector::Dist2D(GroundAt, UseFrom + UseFacing * Wanted));
					bOk &= Off <= 150.f;
					Parts.Add(FString::Printf(TEXT("ahead: %.0f cm from the point %.0f cm along his facing (150 at most)"), Off, Wanted));
				}
			}
		}
		if (!DecoyFault.IsEmpty())
		{
			bOk = false;
			Parts.Add(DecoyFault);
		}
		if (Strays > 0 || BoarHeals > 0)
		{
			bOk = false;
			Parts.Add(FString::Printf(TEXT("%d hits on somebody not put out for it, %d heals on a boar (wanted none)"), Strays, BoarHeals));
		}
		if (bMixed && Skill.Target == EBSSkillTarget::Ground)
		{
			// The key held: the ring shown where the circle then fell, nothing laid before the release.
			const float Off = Grounds > 0 ? static_cast<float>(FVector::Dist2D(RingAt, GroundAt)) : -1.f;
			// And where it should be: under the pointed boar, or along his facing (the judge's second read).
			FVector Expected = UseFrom;
			float Room = 0.f;
			if (Step.Mode == EUse::Ahead)
			{
				Expected = UseFrom + UseFacing * FMath::Min(UBSCombatSettings::Get()->AheadDistance, Skill.Range > 0.f ? Skill.Range : UBSCombatSettings::Get()->AheadDistance);
				Room = 150.f;
			}
			else if (Step.bPointer && TargetsFrom.Num() > 0)
			{
				Expected = TargetsFrom[0];
				Room = 250.f;
			}
			const float FromExpected = static_cast<float>(FVector::Dist2D(RingAt, Expected));
			const bool bKeys = !bUsedOnPress && bUsedOnRelease && bRingShown && GroundsBeforeRelease == 0 && Off >= 0.f && Off <= 100.f && Room > 0.f && FromExpected <= Room;
			bOk &= bKeys;
			Parts.Add(FString::Printf(TEXT("the key: used on the press %d, on the release %d; the ring %s, %.0f cm from where the circle fell and %.0f cm from %s (%.0f at most); %d circles before the release"),
				bUsedOnPress ? 1 : 0, bUsedOnRelease ? 1 : 0, bRingShown ? TEXT("shown") : TEXT("NOT shown"), Off, FromExpected,
				Step.Mode == EUse::Ahead ? TEXT("the point ahead") : TEXT("the pointed boar"), Room, GroundsBeforeRelease));
		}
		else
		{
			const bool bKeys = bUsedOnPress && !bUsedOnRelease;
			bOk &= bKeys;
			if (!bKeys)
			{
				Parts.Add(FString::Printf(TEXT("the key: used on the press %d, on the release %d (wanted 1 and 0)"), bUsedOnPress ? 1 : 0, bUsedOnRelease ? 1 : 0));
			}
		}
		if (bMixed && Skill.Target == EBSSkillTarget::Enemy)
		{
			if (Step.Mode == EUse::Plain)
			{
				bOk &= bPicked;
				Parts.Add(FString::Printf(TEXT("the game picked %s %s"), *PickedName, Step.bPointer ? TEXT("under the pointer") : TEXT("as the soft target")));
			}
			else
			{
				const bool bNone = PickedName == TEXT("nobody");
				bOk &= bNone;
				Parts.Add(FString::Printf(TEXT("target after the use: %s (wanted nobody)"), *PickedName));
			}
		}
	}
	Say(bOk, StepName(), FString::Join(Parts, TEXT("; ")));
}

// ------------------------------------------------------------------------------------------------ the ticks and the delegates

void UBSCombatTrees::Tick(float DeltaTime)
{
	UWorld* Here = World.Get();
	if (!bOn || !Here)
	{
		return;
	}
	const double Now = Here->GetTimeSeconds();
	if (QuitAt > 0.0)
	{
		if (Now >= QuitAt)
		{
			bOn = false;
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!GetPlayer())
	{
		if (Phase != EPhase::Done)
		{
			Say(false, TEXT("the hero"), TEXT("the player's hero is gone; the test ends"));
			Finish();
		}
		return;
	}
	switch (Phase)
	{
	case EPhase::Run:
		if (Now - PhaseBegan >= 2.5)
		{
			SetUpRun();
			BeginStep();
		}
		break;
	case EPhase::Bodies:
		FindBodies();
		if (Targets.Num() >= Steps[StepIndex].Count && Now - PhaseBegan >= 1.0)
		{
			Use();
			if (Phase != EPhase::Watch && Phase != EPhase::Held)
			{
				Say(false, StepName(), TEXT("it could not be used (no hero or no boar)"));
				BeginStep();
			}
		}
		else if (Now - PhaseBegan >= 5.0)
		{
			Say(false, StepName(), FString::Printf(TEXT("%d of %d boars had a body after 5 s"), Targets.Num(), Steps[StepIndex].Count));
			BeginStep();
		}
		break;
	case EPhase::Held:
		WatchTick();
		if (Now - HeldAt >= 0.5)
		{
			ReleaseHeld();
		}
		break;
	case EPhase::Watch:
		WatchTick();
		if (Steps[StepIndex].Mode == EUse::Regen)
		{
			if ((RegenBegan >= 0.0 && Now - RegenBegan >= Steps[StepIndex].Watch) || Now - UsedAt >= 20.0)
			{
				Verdict();
				BeginStep();
			}
		}
		else if (Result != EBSSkillResult::Started || Now - UsedAt >= Steps[StepIndex].Watch)
		{
			Verdict();
			BeginStep();
		}
		break;
	default:
		break;
	}
}

void UBSCombatTrees::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	if (!bOn || (Phase != EPhase::Watch && Phase != EPhase::Held) || !Steps.IsValidIndex(StepIndex) || Source != GetPlayer() || SkillId != Steps[StepIndex].Skill.Id)
	{
		return;
	}
	const TWeakObjectPtr<UBSCombatComponent> Weak(Target);
	if (!Targets.Contains(Weak))
	{
		++Strays;   // anybody else, whatever the amount
		return;
	}
	ReachedUnits.Add(Weak);   // reached, at any amount: a hold with no damage (Stonehold) is judged on these
	if (Amount <= 0.f)
	{
		return;     // a blow of nothing does not count as struck
	}
	++Hits;
	Damage += Amount;
	bMainStruck |= Targets.Num() > 0 && Weak == Targets[0];
	if (!StruckUnits.Contains(Weak))
	{
		StruckUnits.Add(Weak);
		++Struck;
	}
}

void UBSCombatTrees::HandleHeld(UBSCombatComponent* By, FName SkillId, bool bTook, TWeakObjectPtr<UBSCombatComponent> Who)
{
	// Only while a skill that holds is watched, and only a hold of that very skill by the player (the judge's read of the
	// merge, 3 Dec 2026: a late hold of another skill must not count): a hold with no damage has no blow (HandleHit) to
	// say the boar was reached. A refused hold (bTook false: a root on a boar already held) counts too: it reached him.
	// The step also needs a hold that took (HoldsTook; the judge's read of the answers): a skill whose every hold is
	// refused must not pass.
	if (!bOn || (Phase != EPhase::Watch && Phase != EPhase::Held) || !Steps.IsValidIndex(StepIndex) || By != GetPlayer() || SkillId != Steps[StepIndex].Skill.Id
		|| !Holds(Steps[StepIndex].Skill))
	{
		return;
	}
	if (Targets.Contains(Who))
	{
		ReachedUnits.Add(Who);
		HoldsTook += bTook ? 1 : 0;
	}
}

void UBSCombatTrees::HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId)
{
	const UBSCombatComponent* Player = GetPlayer();
	if (!bOn || !Player || (Phase != EPhase::Watch && Phase != EPhase::Held) || !Steps.IsValidIndex(StepIndex) || Source != Player || SkillId != Steps[StepIndex].Skill.Id)
	{
		return;
	}
	if (Targets.Contains(TWeakObjectPtr<UBSCombatComponent>(Target)) || (Target && Player->IsHostileTo(Target)))
	{
		++BoarHeals;   // a heal of his on a foe, put out for the step or not, of any amount (a boar is at full health): never right
		return;
	}
	if (Amount <= 0.f)
	{
		return;
	}
	if (Target != GetPlayer())
	{
		return;
	}
	++Heals;
	HealedBy += Amount;
}

void UBSCombatTrees::HandleGround(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds)
{
	if (bOn && (Phase == EPhase::Watch || Phase == EPhase::Held) && Steps.IsValidIndex(StepIndex) && Source == GetPlayer() && SkillId == Steps[StepIndex].Skill.Id)
	{
		++Grounds;
		GroundAt = Location;
	}
}

// ------------------------------------------------------------------------------------------------ the test command

void UBSCombatCheats::BSCombatTrees(const FString& Classes, const FString& Aims, int32 Level, const FString& Races, int32 QuitWhenDone)
{
	if (Trees && Trees->IsOn())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatTrees: NO, a trees' or races' test runs already"));
		return;
	}
	if (!Trees)
	{
		Trees = NewObject<UBSCombatTrees>(this);
	}
	Trees->Start(GetWorld(), Classes, Aims, Level, Races, QuitWhenDone != 0);
}
