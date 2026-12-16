#include "BSCombatCircle.h"
#include "BSCombatCheats.h"
#include "BSCombatComb.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSight.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSNetSettings.h"
#include "BSNetSkill.h"
#include "BSPlayerKeys.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	const TCHAR* const CircleClasses[] = { TEXT("cl_knight"), TEXT("cl_archer"), TEXT("cl_skirmisher"), TEXT("cl_mage"), TEXT("cl_mender") };
	const FName CircleKind(TEXT("cr_furrow_boar"));

	void SetOldWay(bool bOn)
	{
		if (IConsoleVariable* OldWay = IConsoleManager::Get().FindConsoleVariable(TEXT("bs.OldWay.Fight")))
		{
			OldWay->Set(bOn ? 1 : 0, ECVF_SetByCode);
		}
	}
}

// ------------------------------------------------------------------------------------------------ beginning and end

void UBSCombatCircle::Start(UWorld* InWorld, const FString& InClasses, float InSeconds, const FString& InPictures, bool bInQuit, bool bInOldWay, float InLagSeconds)
{
	World = InWorld;
	Pictures = InPictures.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? FString() : InPictures;
	bQuit = bInQuit;
	bOldWay = bInOldWay;
	Seconds = FMath::Clamp(InSeconds, 9.f, 120.f);
	LagSeconds = FMath::Clamp(InLagSeconds, 0.f, 2.f);
	Classes.Reset();
	for (const TCHAR* Id : CircleClasses)
	{
		if (InClasses.IsEmpty() || InClasses.Equals(TEXT("all"), ESearchCase::IgnoreCase) || InClasses.Equals(Id, ESearchCase::IgnoreCase))
		{
			Classes.Add(FName(Id));
		}
	}
	UBSCombatSubsystem* Combat = InWorld ? UBSCombatSubsystem::Get(InWorld) : nullptr;
	const UBSCreatureSubsystem* Creatures = InWorld ? UBSCreatureSubsystem::Get(InWorld) : nullptr;
	UBSCombatComponent* Player = GetPlayer();
	const ACharacter* Hero = GetHero();
	if (!Combat || !Creatures || !Player || !Hero || Classes.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCircle: NO, it cannot begin (the combat %d, the creatures %d, a hero %d, classes %d)"), Combat ? 1 : 0, Creatures ? 1 : 0, Hero ? 1 : 0, Classes.Num());
		return;
	}
	SetOldWay(bOldWay);
	Combat->OnHit.AddUniqueDynamic(this, &UBSCombatCircle::HandleHit);
	Player->OnCastStarted.AddUniqueDynamic(this, &UBSCombatCircle::HandleCastStarted);
	Player->OnCastEnded.AddUniqueDynamic(this, &UBSCombatCircle::HandleCastEnded);
	Player->OnTargetChanged.AddUniqueDynamic(this, &UBSCombatCircle::HandleTargetChanged);
	Home = Hero->GetActorLocation();
	HomeYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	Yes = No = 0;
	Faults.Reset();
	Steps.Reset();
	ClassIndex = -1;
	QuitAt = -1.0;
	NoPlayerSince = -1.0;
	LastDue = InWorld->GetTimeSeconds();
	bOn = true;
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	const UBSNetSettings* Net = UBSNetSettings::Get();
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle: begins, %d classes, at x=%.0f y=%.0f facing %.0f; %s; the player's hero is asked to face his foe within %.0f degrees and %s to it by himself; ")
		TEXT("the plain attack every %.1f s; a server's judgement %.2f s later with a room of %.0f cm and %.2f s of both speeds"), Classes.Num(), Home.X, Home.Y, HomeYaw,
		bOldWay ? TEXT("THE OLD WAY (bs.OldWay.Fight 1)") : TEXT("the rules as they are"), Player->GetFacingHalfAngle(),
		(Settings->bPlayerTurnsToFoe && !bOldWay) ? TEXT("turns") : TEXT("does not turn"), Settings->AutoAttackSeconds, LagSeconds, Net->SkillReachSlack, Net->SkillLeewaySeconds);
	BeginClass();
}

void UBSCombatCircle::Finish()
{
	Steps.Reset();
	bFighting = false;
	Driving = EDrive::None;
	Drive(0.f, 0.f, 0.f, 0.f);
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get()))
	{
		Creatures->ClearAll();
	}
	if (UBSCombatComponent* Player = GetPlayer())
	{
		Player->CancelCast();
		Player->SetAutoAttack(false);
		Player->ClearTarget();
		Player->OnCastStarted.RemoveDynamic(this, &UBSCombatCircle::HandleCastStarted);
		Player->OnCastEnded.RemoveDynamic(this, &UBSCombatCircle::HandleCastEnded);
		Player->OnTargetChanged.RemoveDynamic(this, &UBSCombatCircle::HandleTargetChanged);
	}
	if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get()))
	{
		Combat->OnHit.RemoveDynamic(this, &UBSCombatCircle::HandleHit);
	}
	SetOldWay(false);
	if (Yes + No == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCircle: done, NO, nothing was checked"));
	}
	else if (bOldWay)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle: done (the old way, bs.OldWay.Fight 1), %d yes and %d no over %d classes; the no: %s"), Yes, No, Classes.Num(),
			Faults.Num() ? *FString::Join(Faults, TEXT("; ")) : TEXT("none"));
	}
	else if (No == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle: done, %d yes and 0 NO over %d classes"), Yes, Classes.Num());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCircle: done, %d yes and %d NO over %d classes; the NO: %s"), Yes, No, Classes.Num(), *FString::Join(Faults, TEXT("; ")));
	}
	if (bQuit && World.IsValid())
	{
		// The script's own last line ends the game, and the runner asks to see it run: the script's wait for this test is
		// over, and its clock jumps to three seconds before that line. With no script running the game is ended from here.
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

void UBSCombatCircle::Then(float InSeconds, TFunction<void()> Step)
{
	const double Now = World.IsValid() ? World->GetTimeSeconds() : 0.0;
	LastDue = FMath::Max(LastDue, Now) + InSeconds;
	Steps.Emplace(LastDue, MoveTemp(Step));
}

void UBSCombatCircle::Tick(float DeltaTime)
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
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = GetHero();
	if (!Player || !Hero)
	{
		// Gone for good is a failure of the run, not a wait.
		NoPlayerSince = NoPlayerSince < 0.0 ? Now : NoPlayerSince;
		if (Now - NoPlayerSince > 5.0)
		{
			Say(false, TEXT("player"), TEXT("the player's hero has been gone for 5 s"));
			Finish();
		}
		return;
	}
	NoPlayerSince = -1.0;
	while (bOn && QuitAt < 0.0 && Steps.Num() > 0 && Steps[0].Key <= Now)
	{
		TFunction<void()> Step = MoveTemp(Steps[0].Value);
		Steps.RemoveAt(0);
		Step();
	}
	UBSCombatComponent* Boar = Foe.Get();
	if (!bOn || QuitAt > 0.0 || !bFighting || !Boar)
	{
		return;
	}
	TickDrive(*Hero, *Player, *Boar);
	TickWatch(DeltaTime, *Hero, *Player, *Boar);
	TickAsks(*Player, *Boar);
}

UBSCombatComponent* UBSCombatCircle::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

ACharacter* UBSCombatCircle::GetHero() const
{
	const UBSCombatComponent* Player = GetPlayer();
	return Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
}

const FBSSkillSpec* UBSCombatCircle::FindSkill(FName SkillId) const
{
	return Skills.FindByPredicate([SkillId](const FBSSkillSpec& Skill) { return Skill.Id == SkillId; });
}

float UBSCombatCircle::AngleToFoe() const
{
	const ACharacter* Hero = GetHero();
	const UBSCombatComponent* Boar = Foe.Get();
	if (!Hero || !Boar)
	{
		return 0.f;
	}
	const FVector To = (Boar->GetUnitLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
	const double Cosine = FVector::DotProduct(Hero->GetActorForwardVector().GetSafeNormal2D(), To);
	return To.IsNearlyZero() ? 0.f : static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cosine, -1.0, 1.0))));
}

void UBSCombatCircle::Say(bool bYes, const FString& What, const FString& Text)
{
	if (bYes)
	{
		++Yes;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle %s %s: yes, %s"), *ClassId.ToString(), *What, *Text);
		return;
	}
	++No;
	Faults.AddUnique(FString::Printf(TEXT("%s %s"), *ClassId.ToString(), *What));
	if (bOldWay)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle %s %s: no (the old way), %s"), *ClassId.ToString(), *What, *Text);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCircle %s %s: NO, %s"), *ClassId.ToString(), *What, *Text);
	}
}

void UBSCombatCircle::Picture(const FString& What) const
{
	if (Pictures.IsEmpty())
	{
		return;
	}
	const FString Name = FString::Printf(TEXT("%s_%d_%s_%s"), *Pictures, ClassIndex + 1, *ClassId.ToString().RightChop(3), *What);
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), Name + TEXT(".png"))), true, false);
}

void UBSCombatCircle::Drive(float Forward, float Right, float Turn, float InSeconds) const
{
	APlayerController* Controller = World.IsValid() ? World->GetFirstPlayerController() : nullptr;
	if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Controller))
	{
		Keys->BSDrive(Forward, Right, Turn, InSeconds);
	}
}

// ------------------------------------------------------------------------------------------------ a class

void UBSCombatCircle::BeginClass()
{
	bFighting = false;
	bInPart = false;
	Driving = EDrive::None;
	Drive(0.f, 0.f, 0.f, 0.f);
	Asks.Reset();
	Trail.Reset();
	AsksJudged = RefusedNoRoom = RefusedWithRoom = 0;
	MostOver = -1.e9f;
	MostRoom = 0.f;
	++ClassIndex;
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = GetHero();
	if (ClassIndex >= Classes.Num() || !Creatures || !Player || !Hero)
	{
		Finish();
		return;
	}
	ClassId = Classes[ClassIndex];
	Player->SetIsPlayer(true);
	Player->CancelCast();
	Player->SetAutoAttack(false);
	Player->ClearTarget();
	Player->SetupHero(ClassId, 4, Player->GetUnitName());
	Player->SetLevel(4, true);
	Cast<IBSHeroPawn>(Hero)->EditIdentity().ClassId = ClassId;
	Player->SetHealthForTest(Player->GetMaxHealth());
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);

	Skills.Reset();
	for (int32 Slot = 1; Slot <= 10; ++Slot)
	{
		FBSSkillSpec Skill;
		if (Player->GetSkillInSlot(Slot, Skill))
		{
			Skills.Add(Skill);
		}
	}
	First = FBSSkillSpec();
	Player->GetSkillInSlot(1, First);
	const bool bMelee = First.Range < 500.f;
	Radius = bMelee ? 230.f : 700.f;

	// The boar he fights in front of him, and another one five metres to its side.
	Creatures->ClearAll();
	Foe.Reset();
	Other.Reset();
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	const FVector Side = FRotator(0.f, HomeYaw + 90.f, 0.f).Vector();
	const FVector At = Home + Way * (bMelee ? 260.f : 800.f);
	Creatures->AddCamp(CircleKind, At, 20.f, 1);
	Creatures->AddCamp(CircleKind, At + Side * 520.f, 20.f, 1);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle %s: level 4; the plain attack is %s (reach %.0f cm, cast %.1f s); he runs round the boar %.0f cm from its middle"), *ClassId.ToString(),
		*First.Name, First.Range, First.CastTime, Radius);

	Then(1.5f, [this]() { BeginFight(); });
	Then(0.2f, [this]() { BeginPart(TEXT("stand")); });
	// A turn key for 0.6 s: at the keys' 190 degrees a second he turns 114 degrees away.
	Then(4.5f, [this]() { EndPart(); BeginPart(TEXT("turn")); Drive(0.f, 0.f, 1.f, 0.6f); });
	Then(0.65f, [this]() { Part.KeysOff = World->GetTimeSeconds(); });
	// A side-step key for 0.4 s.
	Then(4.0f, [this]() { EndPart(); BeginPart(TEXT("step")); Drive(0.f, 1.f, 0.f, 0.4f); });
	Then(0.45f, [this]() { Part.KeysOff = World->GetTimeSeconds(); });
	// Round the boar, jumping, with the other skills pressed on the way.
	Then(4.0f, [this]() { EndPart(); BeginPart(TEXT("round")); Driving = EDrive::Round; NextJump = World->GetTimeSeconds() + 0.8; });
	Then(2.0f, [this]() { Press(2); });
	Then(2.0f, [this]() { Press(3); });
	Then(1.0f, [this]() { Picture(TEXT("round")); });
	Then(1.0f, [this]() { Press(4); });
	Then(2.5f, [this]() { Press(1); });
	Then(FMath::Max(Seconds - 8.5f, 0.5f), [this]() { EndPart(); Driving = EDrive::None; Drive(0.f, 0.f, 0.f, 0.f); BeginPart(TEXT("stop")); Part.KeysOff = World->GetTimeSeconds(); });
	Then(3.0f, [this]() { Picture(TEXT("stop")); });
	// Straight away from it, back to it, and no key.
	// (A boar runs 620 cm a second and a hero 600: it would keep up with one who fights at arm's length, and he would
	// never be out of reach. So his boar is held where it stands for these seconds.)
	Then(0.5f, [this, bMelee]()
	{
		EndPart();
		BeginPart(TEXT("away"));
		Driving = EDrive::Away;
		if (bMelee && Foe.IsValid())
		{
			Foe->ApplyStun(4.0f);
		}
	});
	Then(1.2f, [this]() { Picture(TEXT("away")); });
	Then(1.3f, [this]() { Driving = EDrive::Back; });
	Then(4.0f, [this]()
	{
		if (Driving == EDrive::Back)
		{
			Driving = EDrive::None;
			Drive(0.f, 0.f, 0.f, 0.f);
			Part.KeysOff = World->GetTimeSeconds();
		}
	});
	Then(3.5f, [this]()
	{
		EndPart();
		const UBSNetSettings* Net = UBSNetSettings::Get();
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCircle %s the server's side: %d attacks judged again %.2f s after they began: a server with no room would refuse %d, ")
			TEXT("one with the room of the settings (%.0f cm and %.2f s of both speeds; %.0f cm at the most here) would refuse %d; the reach was overshot by %.0f cm at the most"),
			*ClassId.ToString(), AsksJudged, LagSeconds, RefusedNoRoom, Net->SkillReachSlack, Net->SkillLeewaySeconds, MostRoom, RefusedWithRoom, AsksJudged > 0 ? FMath::Max(MostOver, 0.f) : 0.f);
		if (!bOldWay)
		{
			Say(AsksJudged > 0 && RefusedWithRoom == 0, TEXT("the server's side"), FString::Printf(TEXT("%d of %d attacks would be refused with the room of the settings"), RefusedWithRoom, AsksJudged));
		}
		BeginClass();
	});
}

void UBSCombatCircle::BeginFight()
{
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = GetHero();
	TArray<ABSCreature*> Near;
	if (Creatures)
	{
		Creatures->GetCreaturesNear(Home, 4000.f, Near);
	}
	// The one in front of him is his; the one to its side is the other.
	const FVector Ahead = Home + FRotator(0.f, HomeYaw, 0.f).Vector() * (First.Range < 500.f ? 260.f : 800.f);
	double Best = 1.e18;
	for (ABSCreature* Body : Near)
	{
		UBSCombatComponent* Unit = Body ? Body->GetCombat() : nullptr;
		if (Unit && !Unit->IsDead() && Body->GetCreatureId() == CircleKind)
		{
			const double Distance = FVector::DistSquared2D(Body->GetActorLocation(), Ahead);
			if (Distance < Best)
			{
				Other = Foe;
				Foe = Unit;
				Best = Distance;
			}
			else if (!Other.IsValid())
			{
				Other = Unit;
			}
		}
	}
	if (!Player || !Hero || !Foe.IsValid() || !Other.IsValid())
	{
		Say(false, TEXT("creatures"), FString::Printf(TEXT("%d of 2 Furrow Boars had a body after 1.5 s"), Foe.IsValid() ? (Other.IsValid() ? 2 : 1) : 0));
		Steps.Reset();
		Then(0.2f, [this]() { BeginClass(); });
		return;
	}
	Player->SetTarget(Foe.Get());
	const float Yaw = static_cast<float>((Foe->GetUnitLocation() - Hero->GetActorLocation()).Rotation().Yaw);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	bFighting = true;
	bHadAttack = true;
	bWasInAir = false;
	Quiet = 0.f;
	Part = FPart();
	Part.Name = TEXT("begin");
	bPressing = true;
	const EBSSkillResult Result = Player->UseSkill(1);
	bPressing = false;
	Say(Result == EBSSkillResult::Started && Player->IsAutoAttacking(), TEXT("the fight begins"), FString::Printf(TEXT("%s pressed on %s %.0f cm away: %s; the plain attack is %s"), *First.Name,
		*Foe->GetUnitName(), Player->GetDistanceTo(Foe.Get()), *UBSCombatComponent::ResultText(Result), Player->IsAutoAttacking() ? TEXT("on") : TEXT("off")));
	bHadAttack = Player->IsAutoAttacking();
}

void UBSCombatCircle::BeginPart(const TCHAR* Name)
{
	Part = FPart();
	Part.Name = Name;
	Part.Began = World.IsValid() ? World->GetTimeSeconds() : 0.0;
	bInPart = true;
}

void UBSCombatCircle::Press(int32 Slot)
{
	UBSCombatComponent* Player = GetPlayer();
	FBSSkillSpec Skill;
	if (!Player || !bFighting || !Player->GetSkillInSlot(Slot, Skill))
	{
		return;
	}
	const float Angle = AngleToFoe();
	bPressing = true;
	const EBSSkillResult Result = Player->UseSkill(Slot);
	bPressing = false;
	++Part.Pressed;
	Part.PressedStarted += Result == EBSSkillResult::Started ? 1 : 0;
	// By the rules: a skill with a cast time while he moves, a foe too close or too far, a skill not ready. Anything
	// else that keeps a skill from its foe is the condition under test.
	const bool bByTheRules = Result == EBSSkillResult::Started || Result == EBSSkillResult::Moving || Result == EBSSkillResult::TooClose || Result == EBSSkillResult::OutOfRange
		|| Result == EBSSkillResult::OnCooldown || Result == EBSSkillResult::Busy || Result == EBSSkillResult::Stunned;
	Part.BadRefusals += bByTheRules ? 0 : 1;
	Part.PressedSaid.Add(FString::Printf(TEXT("%s with the boar %.0f degrees off his facing: %s"), *Skill.Name, Angle, *UBSCombatComponent::ResultText(Result)));
}

void UBSCombatCircle::EndPart()
{
	UBSCombatComponent* Player = GetPlayer();
	if (!bInPart || !Player || !World.IsValid())
	{
		return;
	}
	bInPart = false;
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	const double Now = World->GetTimeSeconds();
	const bool bInstant = First.CastTime <= 0.f;
	const bool bMelee = First.Range < 500.f;
	const float QuietMost = Settings->AutoAttackSeconds + 0.6f;
	const bool bKept = Part.TargetChanges == 0 && Part.AttackLost == 0 && Player->GetTarget() == Foe.Get() && Player->IsAutoAttacking();
	const bool bClean = Part.BadRefusals == 0 && Part.HitsOnOthersSingle == 0 && Part.SwingsOutOfReach == 0;
	const float Angle = AngleToFoe();
	bool bYes = bKept && bClean;
	FString Asked;
	if (Part.Name == TEXT("stand"))
	{
		bYes = bYes && Part.Swings >= 2;
		Asked = TEXT("two swings or more while he stands");
	}
	else if (Part.Name == TEXT("turn") || Part.Name == TEXT("step"))
	{
		bYes = bYes && Part.SwingsAfterKeys >= 1 && Part.LongestQuiet <= QuietMost;
		Asked = FString::Printf(TEXT("the attack goes on by itself after the key, with no more than %.1f s in reach without one"), QuietMost);
	}
	else if (Part.Name == TEXT("round"))
	{
		if (bInstant)
		{
			bYes = bYes && Part.SwingsMoving >= 3 && Part.LongestQuiet <= QuietMost && Part.Jumps >= 3;
			Asked = FString::Printf(TEXT("three swings or more on the run, no more than %.1f s in reach without an attack, three jumps or more"), QuietMost);
		}
		else
		{
			bYes = bYes && Part.SwingsMoving == 0 && Part.bWaitedForMoving && Part.PressedStarted >= 1 && Part.Jumps >= 3;
			Asked = TEXT("the plain attack has a cast time: none begun on the run, it waits for him to stand, his instant skills go to the boar, three jumps or more");
		}
	}
	else if (Part.Name == TEXT("stop"))
	{
		bYes = bYes && Part.SwingsAfterKeys >= 1 && Part.FirstAfterKeys <= QuietMost && Angle <= 25.f;
		Asked = FString::Printf(TEXT("the attack goes on within %.1f s of the keys let go, and he has turned to the boar (within 25 degrees)"), QuietMost);
	}
	else if (Part.Name == TEXT("away"))
	{
		if (bMelee)
		{
			bYes = bYes && Part.SwingsAfterKeys >= 1 && Part.FirstAfterKeys <= QuietMost;
			Asked = FString::Printf(TEXT("no swing out of reach (he was %s), and the attack goes on within %.1f s of his return with no key"),
				Part.MostGap > First.Range ? TEXT("out of reach on the way") : TEXT("NEVER out of reach: the boar kept up"), QuietMost);
		}
		else if (bInstant)
		{
			bYes = bYes && Part.SwingsBackTurned >= 1 && Part.SwingsAfterKeys >= 1;
			Asked = TEXT("a swing with his back to the boar on the way, and the attack goes on after his return");
		}
		else
		{
			bYes = bYes && Part.SwingsMoving == 0 && Part.SwingsAfterKeys >= 1 && Part.FirstAfterKeys <= QuietMost;
			Asked = FString::Printf(TEXT("no cast begun on the run, and the attack goes on within %.1f s of his standing again"), QuietMost);
		}
	}
	const FString Pressed = Part.Pressed > 0 ? FString::Printf(TEXT("%d skills pressed, %d begun (%s); "), Part.Pressed, Part.PressedStarted, *FString::Join(Part.PressedSaid, TEXT("; "))) : FString();
	const FString After = Part.KeysOff >= 0.0 ? FString::Printf(TEXT("%d of them after the keys were let go, the first %.1f s after; "), Part.SwingsAfterKeys, Part.FirstAfterKeys) : FString();
	Say(bYes, Part.Name, FString::Printf(TEXT("%.1f s: the plain attack begun %d times (%d on the run, %d with his back to the boar, %d out of reach); %s%s%d blows on the boar, %d on anybody else by a skill for one foe, ")
		TEXT("%d by a skill for many; %.1f s at the most in reach with no attack; %d casts broken; %d jumps; the boar %.0f degrees off his facing at the most and %.0f now, %.0f cm away at the most; ")
		TEXT("the target changed %d times, the plain attack was lost %d times and is %s. Asked: %s"),
		Now - Part.Began, Part.Swings, Part.SwingsMoving, Part.SwingsBackTurned, Part.SwingsOutOfReach, *After, *Pressed, Part.HitsOnFoe, Part.HitsOnOthersSingle, Part.HitsOnOthersArea,
		Part.LongestQuiet, Part.CastsBroken, Part.Jumps, Part.MostAngle, Angle, Part.MostGap, Part.TargetChanges, Part.AttackLost, Player->IsAutoAttacking() ? TEXT("on") : TEXT("OFF"), *Asked));
}

// ------------------------------------------------------------------------------------------------ every frame

void UBSCombatCircle::TickDrive(ACharacter& Hero, UBSCombatComponent& Player, UBSCombatComponent& Boar)
{
	if (Driving == EDrive::None)
	{
		return;
	}
	IBSHeroPawn* Body = Cast<IBSHeroPawn>(&Hero);
	const FVector To = Boar.GetUnitLocation() - Hero.GetActorLocation();
	const float ToYaw = static_cast<float>(To.Rotation().Yaw);
	const double Now = World->GetTimeSeconds();
	if (Driving == EDrive::Round)
	{
		// The boar at his side, as one who runs round it with the forward key and a turn key has it; a little inwards
		// or outwards to keep the distance.
		const float Inward = FMath::Clamp((static_cast<float>(To.Size2D()) - Radius) * 0.6f, -50.f, 70.f);
		Body->SetFacingYaw(ToYaw - 90.f + Inward);
		Drive(1.f, 0.f, 0.f, 0.25f);
		if (Now >= NextJump)
		{
			Hero.Jump();
			NextJump = Now + 1.3;
		}
	}
	else if (Driving == EDrive::Away)
	{
		Body->SetFacingYaw(ToYaw + 180.f);
		Drive(1.f, 0.f, 0.f, 0.25f);
	}
	else if (Driving == EDrive::Back)
	{
		Body->SetFacingYaw(ToYaw);
		Drive(1.f, 0.f, 0.f, 0.25f);
		if (Player.GetDistanceTo(&Boar) <= (First.Range < 500.f ? 100.f : 600.f))
		{
			Driving = EDrive::None;
			Drive(0.f, 0.f, 0.f, 0.f);
			Part.KeysOff = Now;
		}
	}
}

void UBSCombatCircle::TickWatch(float DeltaTime, ACharacter& Hero, UBSCombatComponent& Player, UBSCombatComponent& Boar)
{
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	const double Now = World->GetTimeSeconds();
	const float Gap = Player.GetDistanceTo(&Boar);
	const bool bMoving = Hero.GetVelocity().SizeSquared2D() > FMath::Square(Settings->CastBreakSpeed);
	// Free to attack: the boar in reach, he on his feet and not stunned, and standing if his plain attack is a cast.
	const bool bFree = Gap <= First.Range && Gap >= First.MinRange && !Player.IsStunned() && !Player.IsDead() && (First.CastTime <= 0.f || !bMoving);
	Quiet = bFree ? Quiet + DeltaTime : 0.f;
	Part.LongestQuiet = FMath::Max(Part.LongestQuiet, Quiet);
	Part.MostAngle = FMath::Max(Part.MostAngle, AngleToFoe());
	Part.MostGap = FMath::Max(Part.MostGap, Gap);
	const bool bInAir = Hero.GetCharacterMovement()->IsFalling();
	Part.Jumps += (bInAir && !bWasInAir) ? 1 : 0;
	bWasInAir = bInAir;
	const bool bAttack = Player.IsAutoAttacking();
	Part.AttackLost += (bHadAttack && !bAttack) ? 1 : 0;
	bHadAttack = bAttack;
	const EBSSkillResult Wait = Player.GetAutoAttackWait();
	Part.bWaitedForMoving = Part.bWaitedForMoving || Wait == EBSSkillResult::Moving;
	Part.bWaitedForReach = Part.bWaitedForReach || Wait == EBSSkillResult::OutOfRange;

	// Nobody dies of this test.
	for (UBSCombatComponent* Unit : { &Player, &Boar, Other.Get() })
	{
		if (Unit && !Unit->IsDead() && Unit->GetHealth() < Unit->GetMaxHealth())
		{
			Unit->SetHealthForTest(Unit->GetMaxHealth());
		}
	}

	Trail.Emplace(Now, Hero.GetActorLocation());
	while (Trail.Num() > 1 && Trail[0].Key < Now - 0.5)
	{
		Trail.RemoveAt(0);
	}
}

void UBSCombatCircle::TickAsks(UBSCombatComponent& Player, UBSCombatComponent& Boar)
{
	const double Now = World->GetTimeSeconds();
	const ACharacter* Hero = GetHero();
	const float HeroRadius = Hero ? Hero->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.f;
	const float FoeSpeed = Boar.GetOwner() ? static_cast<float>(Boar.GetOwner()->GetVelocity().Size2D()) : 0.f;
	while (Asks.Num() > 0 && Asks[0].Due <= Now)
	{
		const FAsk Ask = Asks[0];
		Asks.RemoveAt(0);
		// The boar where the server has it by now; the hero where he asked, or where he was a tenth of a second before
		// (moves still on their way), whichever is worse for the ask.
		const FBSFootprint BoarPrint = Boar.GetFootprint();
		const float GapNow = FBSFootprint::Gap(FBSFootprint::Circle(Ask.HeroAt, HeroRadius), BoarPrint);
		const float GapBefore = FBSFootprint::Gap(FBSFootprint::Circle(Ask.HeroBefore, HeroRadius), BoarPrint);
		const float Far = FMath::Max3(GapNow, GapBefore, 0.f);
		const float Close = FMath::Max(FMath::Min(GapNow, GapBefore), 0.f);
		const float Room = FBSNetSkill::ReachRoom(Ask.HeroSpeed, FoeSpeed, *UBSNetSettings::Get());
		++AsksJudged;
		RefusedNoRoom += (FBSNetSkill::InReach(Far, Ask.Range, Ask.MinRange, 0.f) && FBSNetSkill::InReach(Close, Ask.Range, Ask.MinRange, 0.f)) ? 0 : 1;
		RefusedWithRoom += (FBSNetSkill::InReach(Far, Ask.Range, Ask.MinRange, Room) && FBSNetSkill::InReach(Close, Ask.Range, Ask.MinRange, Room)) ? 0 : 1;
		MostOver = FMath::Max(MostOver, Far - Ask.Range);
		MostRoom = FMath::Max(MostRoom, Room);
	}
}

// ------------------------------------------------------------------------------------------------ what combat says

void UBSCombatCircle::HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float InSeconds)
{
	UBSCombatComponent* Player = GetPlayer();
	const ACharacter* Hero = GetHero();
	UBSCombatComponent* Boar = Foe.Get();
	const FBSSkillSpec* Skill = FindSkill(SkillId);
	if (!bOn || !bFighting || !Player || Unit != Player || !Hero || !Boar || !Skill || !World.IsValid())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const float Gap = Player->GetDistanceTo(Boar);
	const bool bMoving = Hero->GetVelocity().SizeSquared2D() > FMath::Square(UBSCombatSettings::Get()->CastBreakSpeed);
	if (!bPressing && SkillId == First.Id)
	{
		++Part.Swings;
		Part.SwingsMoving += bMoving ? 1 : 0;
		Part.SwingsBackTurned += AngleToFoe() > 90.f ? 1 : 0;
		Part.SwingsOutOfReach += Gap > First.Range ? 1 : 0;
		if (Part.KeysOff >= 0.0)
		{
			++Part.SwingsAfterKeys;
			Part.FirstAfterKeys = Part.FirstAfterKeys < 0.f ? static_cast<float>(Now - Part.KeysOff) : Part.FirstAfterKeys;
		}
	}
	// An attack on the foe: the count of the quiet begins again, and a server would be asked.
	if (Skill->Target == EBSSkillTarget::Enemy || (Skill->Target == EBSSkillTarget::Ground && Gap <= Skill->Range))
	{
		Quiet = 0.f;
	}
	if (Skill->Target == EBSSkillTarget::Enemy)
	{
		FAsk Ask;
		Ask.Due = Now + LagSeconds;
		Ask.HeroAt = Hero->GetActorLocation();
		Ask.HeroBefore = Ask.HeroAt;
		for (const TPair<double, FVector>& Was : Trail)
		{
			if (Was.Key >= Now - 0.1)
			{
				Ask.HeroBefore = Was.Value;
				break;
			}
		}
		Ask.HeroSpeed = static_cast<float>(Hero->GetVelocity().Size2D());
		Ask.Range = Skill->Range;
		Ask.MinRange = Skill->MinRange;
		Asks.Add(Ask);
	}
}

void UBSCombatCircle::HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted)
{
	const FBSSkillSpec* Skill = FindSkill(SkillId);
	if (bOn && bFighting && Unit == GetPlayer() && Skill && Skill->CastTime > 0.f && !bCompleted)
	{
		++Part.CastsBroken;
	}
}

void UBSCombatCircle::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Struck, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	if (!bOn || !bFighting || !Source || Source != GetPlayer() || Struck == Source)
	{
		return;
	}
	const FBSSkillSpec* Skill = FindSkill(SkillId);
	if (Struck == Foe.Get())
	{
		++Part.HitsOnFoe;
	}
	else if (Skill && Skill->Target == EBSSkillTarget::Enemy && Skill->Radius <= 0.f)
	{
		++Part.HitsOnOthersSingle;
	}
	else
	{
		++Part.HitsOnOthersArea;
	}
}

void UBSCombatCircle::HandleTargetChanged(UBSCombatComponent* Unit, UBSCombatComponent* NewTarget)
{
	if (bOn && bFighting && Unit == GetPlayer() && NewTarget != Foe.Get())
	{
		++Part.TargetChanges;
	}
}

// ------------------------------------------------------------------------------------------------ the test command

void UBSCombatCheats::BSCombatCircle(const FString& InClasses, float Seconds, const FString& Pictures, int32 QuitWhenDone, int32 OldWay, float LagSeconds)
{
	if ((Comb && Comb->IsOn()) || (CombKinds && CombKinds->IsOn()) || (Sight && Sight->IsOn()) || (Circle && Circle->IsOn()))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCircle: NO, a comb, a sight test or a circle test runs already"));
		return;
	}
	if (!Circle)
	{
		Circle = NewObject<UBSCombatCircle>(this);
	}
	Circle->Start(GetWorld(), InClasses, Seconds, Pictures, QuitWhenDone != 0, OldWay != 0, LagSeconds);
}
