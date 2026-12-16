#include "BSCombatClickTest.h"
#include "BSCombatCheats.h"
#include "BSCombatCircle.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSPlayerKeys.h"
#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	const FName ClickKind(TEXT("cr_furrow_boar"));

	void SetOldClick(bool bOn)
	{
		if (IConsoleVariable* OldWay = IConsoleManager::Get().FindConsoleVariable(TEXT("bs.OldWay.Click")))
		{
			OldWay->Set(bOn ? 1 : 0, ECVF_SetByCode);
		}
	}

	/** Pixels from a point to the line between two others. */
	double ToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D Way = B - A;
		const double Length = Way.SizeSquared();
		const double Share = Length > 1.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Way) / Length, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(Point, A + Way * Share);
	}

	const TCHAR* Want(bool bAttack)
	{
		return bAttack ? TEXT("on") : TEXT("over");
	}
}

// ------------------------------------------------------------------------------------------------ beginning and end

void UBSCombatClickTest::Start(UWorld* InWorld, const FString& InPictures, bool bInQuit, bool bInOldWay)
{
	World = InWorld;
	Pictures = InPictures.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? FString() : InPictures;
	bQuit = bInQuit;
	bOldWay = bInOldWay;
	UBSCombatSubsystem* Combat = InWorld ? UBSCombatSubsystem::Get(InWorld) : nullptr;
	UBSCombatComponent* Player = GetPlayer();
	const ACharacter* Hero = GetHero();
	const APlayerController* Controller = GetController();
	if (!Combat || !UBSCreatureSubsystem::Get(InWorld) || !Player || !Hero || !Controller)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatClickTest: NO, it cannot begin (the combat %d, a hero %d, a controller %d)"), Combat ? 1 : 0, Hero ? 1 : 0, Controller ? 1 : 0);
		return;
	}
	SetOldClick(bOldWay);
	Combat->OnHit.AddUniqueDynamic(this, &UBSCombatClickTest::HandleHit);
	Combat->OnProjectileLaunched.AddUniqueDynamic(this, &UBSCombatClickTest::HandleLaunched);
	Player->OnCastStarted.AddUniqueDynamic(this, &UBSCombatClickTest::HandleCastStarted);
	Player->OnCastEnded.AddUniqueDynamic(this, &UBSCombatClickTest::HandleCastEnded);
	Home = Hero->GetActorLocation();
	HomeYaw = static_cast<float>(Controller->GetControlRotation().Yaw);
	HomeLook = Controller->GetControlRotation();
	Yes = No = 0;
	PictureCount = 0;
	Faults.Reset();
	Steps.Reset();
	QuitAt = -1.0;
	NextStun = 0.0;
	LastDue = InWorld->GetTimeSeconds();
	bOn = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest: begins at x=%.0f y=%.0f, the camera looking at %.0f degrees; %s"), Home.X, Home.Y, HomeYaw,
		bOldWay ? TEXT("THE OLD WAY (bs.OldWay.Click 1)") : TEXT("the rules as they are"));

	SetupClass(TEXT("cl_knight"));
	Then(1.5f, [this]() { FindBoars(); });

	// Clicks that end the fight.
	Case(TEXT("a click on the ground"), [this]() { FindSpots(); Click(Ground); }, false, EWant::None, true);
	Case(TEXT("a click on a wall"), [this]() { FindSpots(); Click(Wall); }, false, EWant::None, true);
	Case(TEXT("a click on the sky"), [this]() { FindSpots(); Click(Sky); }, false, EWant::None, true);
	Case(TEXT("a click on a thing of a quest"), [this]()
	{
		FindSpots();
		if (!Thing.bFound)
		{
			ActWhat = TEXT("no thing of a quest in the picture here: not tried");
			return;
		}
		Click(Thing);
	}, false, EWant::None, true);

	// Clicks that let it go on.
	Case(TEXT("a click on the foe"), [this]()
	{
		FSpot Spot;
		if (!UnitSpot(Foe.Get(), Spot))
		{
			ActFault = TEXT("the foe is not in the picture");
			return;
		}
		Click(Spot);
	}, true, EWant::Foe, true);
	Case(TEXT("a click on the foe's name plate"), [this]()
	{
		// The camera's test press takes the plate of the body nearest to the hero: the foe, at his side.
		const ACharacter* Hero = GetHero();
		const AActor* Nearest = nullptr;
		double Best = TNumericLimits<double>::Max();
		for (TActorIterator<APawn> It(World.Get()); It; ++It)
		{
			const double Distance = Hero ? FVector::DistSquared(It->GetActorLocation(), Hero->GetActorLocation()) : 0.0;
			if (*It != Hero && Distance < Best)
			{
				Best = Distance;
				Nearest = *It;
			}
		}
		if (!Foe.IsValid() || Nearest != Foe->GetOwner())
		{
			ActFault = FString::Printf(TEXT("the body nearest to the hero is %s, not the foe"), *GetNameSafe(Nearest));
			return;
		}
		ActWhat = FString::Printf(TEXT("a left click on the name plate of %s, %.0f cm from the hero"), *Foe->GetUnitName(), FMath::Sqrt(Best));
		Console(TEXT("BSCamPressPlate left"));
		ReleaseLater(TEXT("left"), 0.1f);
	}, true, EWant::Foe, true);
	Case(TEXT("a click on the action bar"), [this]()
	{
		// The tenth slot, empty for a Knight.
		ActWhat = TEXT("a left click on the action bar's tenth slot (empty)");
		Console(TEXT("BSCamPressPart left actionbar 0.783 0.42"));
		ReleaseLater(TEXT("left"), 0.1f);
	}, true, EWant::Foe, false);
	Case(TEXT("a click on the target frame"), [this]()
	{
		ActWhat = TEXT("a left click on the middle of the target frame");
		Console(TEXT("BSCamPressPart left target 0.5 0.5"));
		ReleaseLater(TEXT("left"), 0.1f);
	}, true, EWant::Foe, false);
	Case(TEXT("a right click on the ground"), [this]() { FindSpots(); Click(Ground, TEXT("right")); }, true, EWant::Foe, false);

	// A cast when the click comes: one pressed by a key goes on to its end; the plain attack's own is given up.
	Case(TEXT("a click in a cast pressed by a key"), [this]()
	{
		UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
		UBSCombatComponent* Player = GetPlayer();
		int32 CastSlot = 0;
		for (int32 Slot = 1; Slot <= 10 && Player && !CastSlot; ++Slot)
		{
			FBSSkillSpec Skill;
			if (Player->GetSkillInSlot(Slot, Skill) && Skill.CastTime >= 0.4f)
			{
				CastSlot = Slot;
			}
		}
		if (!Combat || !Player || !CastSlot)
		{
			ActFault = TEXT("the Knight has no skill with a cast of 0.4 s or more");
			return;
		}
		CastEnded = 0;
		CastBlowsOnFoe = 0;
		bCastCompleted = false;
		bWatchCast = true;
		bPressing = true;
		const EBSSkillResult Result = Combat->UsePlayerSkill(CastSlot);
		bPressing = false;
		FBSSkillSpec Pressed;
		Player->GetSkillInSlot(CastSlot, Pressed);
		if (Result != EBSSkillResult::Started || !Player->IsCasting() || Player->GetCastSkillId() != Pressed.Id)
		{
			ActFault = FString::Printf(TEXT("the key %d began no cast of %s: %s"), CastSlot, *Pressed.Name, *UBSCombatComponent::ResultText(Result));
			return;
		}
		CastSkill = Pressed.Id;
		Soon(0.2f, [this]()
		{
			const UBSCombatComponent* Caster = GetPlayer();
			if (!Caster || !Caster->IsCasting() || Caster->GetCastSkillId() != CastSkill || CastEnded > 0)
			{
				ActFault = FString::Printf(TEXT("%s was over before the click"), *CastSkill.ToString());
				return;
			}
			FindSpots();
			Click(Ground);
			ActWhat = FString::Printf(TEXT("%s pressed by a key, and 0.2 s into it, while it was cast, %s"), *CastSkill.ToString(), *ActWhat);
		});
	}, false, EWant::None, true, 1.4f);
	Then(0.f, [this]()
	{
		Say(ActFault.IsEmpty() && bCastAtRelease && CastEnded == 1 && bCastCompleted && CastBlowsOnFoe > 0, TEXT("the cast pressed by a key"),
			FString::Printf(TEXT("%s %s when the click was let go; it ended %d times since the press; %s; it struck the foe %d times"), *CastSkill.ToString(),
				bCastAtRelease ? TEXT("was still cast") : TEXT("was NOT cast any more"), CastEnded, CastEnded == 0 ? TEXT("it never ended") : bCastCompleted ? TEXT("it was done") : TEXT("it was BROKEN"), CastBlowsOnFoe));
		bWatchCast = false;
	});

	Then(0.5f, [this]() { SetupClass(TEXT("cl_mage")); });
	Then(0.5f, [this]()
	{
		// The Mage's first Rune Bolt is his key's; the next one is the plain attack's own, and the click comes 0.3 s into it.
		Fight();
		ClickFrameBefore = GetClickFrame();
		CastEnded = 0;
		bCastCompleted = false;
		bCastAtRelease = false;
		ReleaseFrame = 0;
		bWantAutoCast = true;
	});
	Then(6.0f, [this]() { CheckMageCast(); });
	Then(0.2f, [this]() { Picture(TEXT("a click in the plain attack's cast")); });
	StartDrags();
}

void UBSCombatClickTest::CheckMageCast()
{
	if (ActFault.IsEmpty() && bWatchCast && (ReleaseFrame == 0 || GFrameCounter < ReleaseFrame + 4) && ++CheckWaits < 120)
	{
		PendingCheck = [this]() { CheckMageCast(); };
		return;
	}
	CheckWaits = 0;
	const UBSCombatComponent* Player = GetPlayer();
	const bool bAttack = Player && Player->IsAutoAttacking();
	const bool bClicked = GetClickFrame() != ClickFrameBefore;
	Say(ActFault.IsEmpty() && bWatchCast && bCastAtRelease && CastEnded == 1 && !bCastCompleted && !bAttack && Player && !Player->GetTarget() && bClicked, TEXT("a click in the plain attack's cast"),
		FString::Printf(TEXT("the Mage's plain attack began %s by itself%s; %s; it %s when the click was let go; it ended %d times since and %s; the plain attack is %s, the target is %s"),
			bWatchCast ? *CastSkill.ToString() : TEXT("no cast"), bWatchCast ? TEXT(" and 0.3 s into it a left click came on the ground") : TEXT(""),
			ActFault.IsEmpty() ? *ActWhat : *ActFault, bCastAtRelease ? TEXT("was still cast") : TEXT("was NOT cast any more"), CastEnded,
			CastEnded == 0 ? TEXT("never ended") : bCastCompleted ? TEXT("it was DONE") : TEXT("it was given up"), bAttack ? TEXT("on") : TEXT("over"), *TargetName()));
	bWatchCast = false;
	bWantAutoCast = false;
}

void UBSCombatClickTest::StartDrags()
{
	// Drags: the camera's (left) and steering (right). The camera turns, so they come last.
	Then(0.3f, [this]() { SetupClass(TEXT("cl_knight")); });
	Case(TEXT("a left drag"), [this]()
	{
		FindSpots();
		if (!Ground.bFound)
		{
			ActFault = TEXT("no ground in the picture");
			return;
		}
		ActWhat = FString::Printf(TEXT("the left button pressed at %.0f %.0f, the mouse moved 160 counts in 0.15 s, let go 0.45 s after the press"), Ground.At.X, Ground.At.Y);
		bWantTurn = true;
		Console(FString::Printf(TEXT("BSCamPress left %.0f %.0f"), Ground.At.X, Ground.At.Y));
		Soon(0.05f, [this]() { Console(TEXT("BSCamDragPixels 160 0 0.15")); });
		ReleaseLater(TEXT("left"), 0.45f);
	}, true, EWant::Foe, false, 1.0f);
	Case(TEXT("a right drag"), [this]()
	{
		FindSpots();
		if (!Ground.bFound)
		{
			ActFault = TEXT("no ground in the picture");
			return;
		}
		ActWhat = FString::Printf(TEXT("the right button pressed at %.0f %.0f, the mouse moved 200 counts in 0.3 s, let go 0.5 s after the press"), Ground.At.X, Ground.At.Y);
		bWantTurn = true;
		Console(FString::Printf(TEXT("BSCamPress right %.0f %.0f"), Ground.At.X, Ground.At.Y));
		Soon(0.05f, [this]() { Console(TEXT("BSCamDragPixels 200 0 0.3")); });
		ReleaseLater(TEXT("right"), 0.5f);
	}, true, EWant::Foe, false, 1.0f);
	StartOthers();
}

void UBSCombatClickTest::StartOthers()
{
	// A click on the other boar, last: by the old way the attack goes on to it, and the fight with the foe is over for
	// the cases after it.
	Then(0.3f, [this]() { SetupClass(TEXT("cl_knight")); });
	Case(TEXT("a click on another boar"), [this]()
	{
		FSpot Spot;
		if (!UnitSpot(Other.Get(), Spot))
		{
			ActFault = TEXT("the other boar is not in the picture, or the foe stands before it");
			return;
		}
		Click(Spot);
	}, false, EWant::Other, true);

	// The Archer's plain attack reaches the other boar: a click on it must not turn his shots to it.
	Then(0.5f, [this]() { SetupClass(TEXT("cl_archer")); });
	Case(TEXT("an Archer's click on another boar"), [this]()
	{
		FSpot Spot;
		if (!UnitSpot(Other.Get(), Spot))
		{
			ActFault = TEXT("the other boar is not in the picture, or the foe stands before it");
			return;
		}
		Click(Spot);
		BlowsOnOther = 0;
		LaunchesAtOther = 0;
		bCountBlows = true;
	}, false, EWant::Other, true);
	Then(2.5f, [this]()
	{
		const UBSCombatComponent* Player = GetPlayer();
		const bool bAttack = Player && Player->IsAutoAttacking();
		const float Gap = (Player && Other.IsValid()) ? Player->GetDistanceTo(Other.Get()) : -1.f;
		Say(BlowsOnOther == 0 && LaunchesAtOther == 0 && Gap >= 0.f && Gap < 3000.f && !bAttack && Player && Player->GetTarget() == Other.Get(), TEXT("an Archer's click on another boar, 2.5 s later"),
			FString::Printf(TEXT("the boar he chose stands %.0f cm from him, within his Quick Shot's 30 m; since the click he shot at it %d times and struck it %d times; the plain attack is %s, the target is %s"),
				Gap, LaunchesAtOther, BlowsOnOther, bAttack ? TEXT("on") : TEXT("over"), *TargetName()));
		bCountBlows = false;
	});

	Then(0.5f, [this]() { Finish(); });
}

void UBSCombatClickTest::Finish()
{
	Steps.Reset();
	AutoCastClickAt = -1.0;
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get()))
	{
		Creatures->ClearAll();
	}
	if (UBSCombatComponent* Player = GetPlayer())
	{
		Player->CancelCast();
		Player->SetAutoAttack(false);
		Player->ClearTarget();
		Player->OnCastStarted.RemoveDynamic(this, &UBSCombatClickTest::HandleCastStarted);
		Player->OnCastEnded.RemoveDynamic(this, &UBSCombatClickTest::HandleCastEnded);
	}
	if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get()))
	{
		Combat->OnHit.RemoveDynamic(this, &UBSCombatClickTest::HandleHit);
		Combat->OnProjectileLaunched.RemoveDynamic(this, &UBSCombatClickTest::HandleLaunched);
	}
	SetOldClick(false);
	if (Yes + No == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatClickTest: done, NO, nothing was checked"));
	}
	else if (bOldWay)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest: done (the old way, bs.OldWay.Click 1), %d yes and %d no; the no: %s"), Yes, No, Faults.Num() ? *FString::Join(Faults, TEXT("; ")) : TEXT("none"));
	}
	else if (No == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest: done, %d yes and 0 NO"), Yes);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatClickTest: done, %d yes and %d NO; the NO: %s"), Yes, No, *FString::Join(Faults, TEXT("; ")));
	}
	if (bQuit && World.IsValid())
	{
		// As BSCombatCircle: the script's clock jumps to three seconds before its own last line, which ends the game.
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

void UBSCombatClickTest::Then(float InSeconds, TFunction<void()> Step)
{
	const double Now = World.IsValid() ? World->GetTimeSeconds() : 0.0;
	LastDue = FMath::Max(LastDue, Now) + InSeconds;
	Steps.Emplace(LastDue, MoveTemp(Step));
}

void UBSCombatClickTest::Soon(float InSeconds, TFunction<void()> Step)
{
	const double Due = (World.IsValid() ? World->GetTimeSeconds() : 0.0) + InSeconds;
	int32 Index = 0;
	while (Index < Steps.Num() && Steps[Index].Key <= Due)
	{
		++Index;
	}
	Steps.Insert(TPair<double, TFunction<void()>>(Due, MoveTemp(Step)), Index);
}

void UBSCombatClickTest::Tick(float DeltaTime)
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
	if (!GetPlayer() || !GetHero())
	{
		Say(false, TEXT("player"), TEXT("the player's hero is gone"));
		Finish();
		return;
	}
	// All three stay alive (whole after every blow: a boar has 60 health and a strong blow halves it), and the other
	// boar where it was put.
	for (UBSCombatComponent* Unit : { GetPlayer(), Foe.Get(), Other.Get() })
	{
		if (Unit && !Unit->IsDead() && Unit->GetHealth() < Unit->GetMaxHealth())
		{
			Unit->SetHealthForTest(Unit->GetMaxHealth());
		}
	}
	if (UBSCombatComponent* Still = Other.Get())
	{
		if (Now >= NextStun)
		{
			Still->ApplyStun(2.f);
			NextStun = Now + 1.5;
		}
		// (A stunned boar of the same kind is still drawn to the fight: it is put back where it stood.)
		AActor* Body = Still->GetOwner();
		if (Body && FVector::DistSquared2D(Body->GetActorLocation(), OtherSpot) > FMath::Square(50.0))
		{
			Body->SetActorLocation(OtherSpot, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	if (AutoCastClickAt > 0.0 && Now >= AutoCastClickAt)
	{
		AutoCastClickAt = -1.0;
		const UBSCombatComponent* Caster = GetPlayer();
		if (!Caster || !Caster->IsCasting() || Caster->GetCastSkillId() != CastSkill || CastEnded > 0)
		{
			ActFault = FString::Printf(TEXT("%s was over before the click"), *CastSkill.ToString());
		}
		else
		{
			FindSpots();
			Click(Ground);
		}
	}
	if (!PendingRelease.IsEmpty() && Now >= ReleaseDue)
	{
		const FString Button = PendingRelease;
		PendingRelease.Reset();
		Release(Button);
	}
	// A check that waits for its click's frames runs alone: no later step comes before it.
	if (PendingCheck)
	{
		TFunction<void()> Next = MoveTemp(PendingCheck);
		PendingCheck = nullptr;
		Next();
		return;
	}
	// One step a frame: a hitch never runs a press, its release and its check in one frame.
	if (bOn && QuitAt < 0.0 && Steps.Num() > 0 && Steps[0].Key <= Now)
	{
		TFunction<void()> Step = MoveTemp(Steps[0].Value);
		Steps.RemoveAt(0);
		Step();
	}
}

// ------------------------------------------------------------------------------------------------ the fight

void UBSCombatClickTest::SetupClass(FName InClassId)
{
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = GetHero();
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	if (!Player || !Hero || !Creatures)
	{
		return;
	}
	ClassId = InClassId;
	Player->SetIsPlayer(true);
	Player->CancelCast();
	Player->SetAutoAttack(false);
	Player->ClearTarget();
	Player->SetupHero(ClassId, 4, Player->GetUnitName());
	Player->SetLevel(4, true);
	if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero))
	{
		Body->EditIdentity().ClassId = ClassId;
		Body->SetFacingYaw(HomeYaw);
	}
	Player->SetHealthForTest(Player->GetMaxHealth());
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (APlayerController* Controller = GetController())
	{
		Controller->SetControlRotation(HomeLook);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest: the hero is a %s of level 4"), *ClassId.ToString());

	// The first time: the boar he fights in front of him, and another one to its right.
	if (!Foe.IsValid())
	{
		Creatures->ClearAll();
		const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
		const FVector Side = FRotator(0.f, HomeYaw + 90.f, 0.f).Vector();
		const FVector At = Home + Way * 300.f;
		Creatures->AddCamp(ClickKind, At, 20.f, 1);
		Creatures->AddCamp(ClickKind, At + Side * 450.f, 20.f, 1);
	}
}

void UBSCombatClickTest::FindBoars()
{
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	TArray<ABSCreature*> Near;
	if (Creatures)
	{
		Creatures->GetCreaturesNear(Home, 3000.f, Near);
	}
	const FVector Ahead = Home + FRotator(0.f, HomeYaw, 0.f).Vector() * 300.f;
	double Best = 1.e18;
	for (ABSCreature* Body : Near)
	{
		UBSCombatComponent* Unit = Body ? Body->GetCombat() : nullptr;
		if (Unit && !Unit->IsDead() && Body->GetCreatureId() == ClickKind)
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
	if (!Foe.IsValid() || !Other.IsValid())
	{
		Say(false, TEXT("creatures"), FString::Printf(TEXT("%d of 2 Furrow Boars had a body after 1.5 s"), Foe.IsValid() ? (Other.IsValid() ? 2 : 1) : 0));
		Finish();
		return;
	}
	// Both boars run at the hero as soon as they see him: the other one is put back where its camp was, 4.5 m to the
	// right of the foe's, on the ground, and held there.
	Other->ApplyStun(2.f);
	NextStun = World->GetTimeSeconds() + 1.5;
	AActor* OtherBody = Other->GetOwner();
	if (OtherBody)
	{
		const FVector Side = FRotator(0.f, HomeYaw + 90.f, 0.f).Vector();
		FVector Spot = Ahead + Side * 450.f;
		FHitResult Hit;
		FCollisionQueryParams Params(TEXT("BSCombatClickTestGround"), false, OtherBody);
		Params.AddIgnoredActor(Foe->GetOwner());
		Params.AddIgnoredActor(GetHero());
		if (World->LineTraceSingleByChannel(Hit, Spot + FVector(0.f, 0.f, 2000.f), Spot - FVector(0.f, 0.f, 2000.f), ECC_Visibility, Params))
		{
			Spot.Z = Hit.ImpactPoint.Z + OtherBody->GetSimpleCollisionHalfHeight() + 2.f;
		}
		else
		{
			Spot.Z = OtherBody->GetActorLocation().Z;
		}
		OtherBody->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
		OtherSpot = Spot;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest: the foe is %s, %.0f cm from the hero; the other boar %s stands %.0f cm from it, held there"), *Foe->GetUnitName(),
		GetPlayer() ? GetPlayer()->GetDistanceTo(Foe.Get()) : -1.f, *Other->GetUnitName(), Foe->GetDistanceTo(Other.Get()));
}

void UBSCombatClickTest::Fight(int32 Slot)
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Boar = Foe.Get();
	if (!Combat || !Player || !Boar)
	{
		return;
	}
	ActWhat.Reset();
	ActFault.Reset();
	bCountBlows = false;
	bWatchCast = false;
	bWantAutoCast = false;
	AutoCastClickAt = -1.0;
	Player->CancelCast();
	Player->SetTarget(Boar);
	bPressing = true;
	const EBSSkillResult Result = Combat->UsePlayerSkill(Slot);
	bPressing = false;
	if (!Player->IsAutoAttacking())
	{
		Player->SetAutoAttack(true);
	}
	FBSSkillSpec Skill;
	Player->GetSkillInSlot(Slot, Skill);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest: the fight begins anew: %s pressed on %s, %.0f cm away: %s; the plain attack is %s"), *Skill.Name, *Boar->GetUnitName(),
		Player->GetDistanceTo(Boar), *UBSCombatComponent::ResultText(Result), Player->IsAutoAttacking() ? TEXT("on") : TEXT("off"));
}

void UBSCombatClickTest::Case(const FString& Name, TFunction<void()> Act, bool bAttackAfter, EWant TargetAfter, bool bGameClick, float Wait)
{
	Then(0.3f, [this]() { Fight(); });
	Then(1.2f, [this, Act]()
	{
		const UBSCombatComponent* Player = GetPlayer();
		bFightBefore = Player && Player->IsAutoAttacking() && Foe.IsValid() && Player->GetTarget() == Foe.Get();
		const APlayerController* Controller = GetController();
		YawBefore = Controller ? static_cast<float>(Controller->GetControlRotation().Yaw) : 0.f;
		bWantTurn = false;
		ReleaseFrame = 0;
		ClickFrameBefore = GetClickFrame();
		Act();
	});
	Then(Wait, [this, Name, bAttackAfter, TargetAfter, bGameClick]() { Check(Name, bAttackAfter, TargetAfter, bGameClick); });
	Then(0.2f, [this, Name]() { Picture(Name); });
}

void UBSCombatClickTest::Check(const FString& Name, bool bAttackAfter, EWant TargetAfter, bool bGameClick)
{
	const UBSCombatComponent* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	// What a click starts is known some frames after its release: wait for them (at most two seconds).
	if (ActFault.IsEmpty() && !ActWhat.StartsWith(TEXT("no thing")) && (ReleaseFrame == 0 || GFrameCounter < ReleaseFrame + 4) && ++CheckWaits < 120)
	{
		PendingCheck = [this, Name, bAttackAfter, TargetAfter, bGameClick]() { Check(Name, bAttackAfter, TargetAfter, bGameClick); };
		return;
	}
	CheckWaits = 0;
	if (ActFault.IsEmpty() && ActWhat.StartsWith(TEXT("no thing")))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest %s: %s"), *Name, *ActWhat);
		return;
	}
	const UBSCombatComponent* Wanted = TargetAfter == EWant::Foe ? Foe.Get() : (TargetAfter == EWant::Other ? Other.Get() : nullptr);
	const bool bAttack = Player->IsAutoAttacking();
	const bool bClicked = GetClickFrame() != ClickFrameBefore;
	const APlayerController* Controller = GetController();
	const float Turned = Controller ? FMath::Abs(FRotator::NormalizeAxis(static_cast<float>(Controller->GetControlRotation().Yaw) - YawBefore)) : 0.f;
	const bool bRight = ActFault.IsEmpty() && ReleaseFrame > 0 && bFightBefore && bAttack == bAttackAfter && Player->GetTarget() == Wanted && bClicked == bGameClick && (!bWantTurn || Turned > 3.f);
	Say(bRight, Name, FString::Printf(TEXT("%s%s; the game %s (wanted: %s); the plain attack is %s (wanted: %s); the target is %s (wanted: %s)%s"),
		ActFault.IsEmpty() ? *ActWhat : *FString::Printf(TEXT("it could not be done: %s"), *ActFault), bFightBefore ? TEXT("") : TEXT(" (BUT the fight was not on before it)"),
		bClicked ? TEXT("had a left click") : TEXT("had no left click"), bGameClick ? TEXT("one") : TEXT("none"), Want(bAttack), Want(bAttackAfter), *TargetName(), Wanted ? *Wanted->GetUnitName() : TEXT("none"),
		bWantTurn ? *FString::Printf(TEXT("; the camera turned %.0f degrees"), Turned) : TEXT("")));
}

// ------------------------------------------------------------------------------------------------ the picture's points

void UBSCombatClickTest::FindSpots()
{
	Ground = FSpot();
	Wall = FSpot();
	Sky = FSpot();
	Thing = FSpot();
	const APlayerController* Controller = GetController();
	const ACharacter* Hero = GetHero();
	UWorld* Here = World.Get();
	if (!Controller || !Hero || !Here)
	{
		return;
	}
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);

	// Every body, from below its feet to above its name plate.
	TArray<TPair<FVector2D, FVector2D>> Bodies;
	for (TActorIterator<APawn> It(Here); It; ++It)
	{
		const FVector At = It->GetActorLocation();
		FVector2D Low;
		FVector2D High;
		if (Controller->ProjectWorldLocationToScreen(At - FVector(0.0, 0.0, 100.0), Low) && Controller->ProjectWorldLocationToScreen(At + FVector(0.0, 0.0, 250.0), High))
		{
			Bodies.Emplace(Low, High);
		}
	}
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(Here);
	double BestGround = 0.0;
	double BestWall = 0.0;
	double BestSky = 0.0;
	double BestThing = 0.0;
	FCollisionQueryParams Params(TEXT("BSCombatClickTest"), true, Hero);
	for (double ShareY = 0.06; ShareY <= 0.80; ShareY += 0.02)
	{
		for (double ShareX = 0.22; ShareX <= 0.80; ShareX += 0.02)
		{
			// Inside the interface's free middle: the frames are at the top left and the map at the top right.
			if (ShareY < 0.16 && (ShareX < 0.44 || ShareX > 0.82))
			{
				continue;
			}
			const FVector2D At(ShareX * Width, ShareY * Height);
			double Room = 1.e9;
			for (const TPair<FVector2D, FVector2D>& Body : Bodies)
			{
				Room = FMath::Min(Room, ToSegment(At, Body.Key, Body.Value));
			}
			FVector Origin;
			FVector Direction;
			if (Room < 170.0 || !Controller->DeprojectScreenPositionToWorld(At.X, At.Y, Origin, Direction))
			{
				continue;
			}
			FName ThingId;
			int32 Point = 0;
			if (Quests && Quests->FindThingAtScreen(static_cast<float>(At.X), static_cast<float>(At.Y), ThingId, Point))
			{
				if (Room > BestThing)
				{
					BestThing = Room;
					Thing = { true, At, FString::Printf(TEXT("on the thing %s #%d"), *ThingId.ToString(), Point + 1) };
				}
				continue;
			}
			const FVector End = Origin + Direction * 200000.0;
			FHitResult Hit;
			const bool bHit = Here->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params);
			FHitResult Body;
			if (Here->LineTraceSingleByObjectType(Body, Origin, bHit ? FVector(Hit.ImpactPoint) : End, FCollisionObjectQueryParams(ECC_Pawn), Params))
			{
				continue;
			}
			if (!bHit)
			{
				if (Direction.Z > 0.03 && Room > BestSky)
				{
					BestSky = Room;
					Sky = { true, At, TEXT("on the sky (nothing within 2 km)") };
				}
			}
			else if (Hit.Distance < 6000.0 && Hit.ImpactNormal.Z >= 0.8)
			{
				if (Room > BestGround)
				{
					BestGround = Room;
					Ground = { true, At, FString::Printf(TEXT("on the ground (%s, %.1f m away)"), *GetNameSafe(Hit.GetActor()), Hit.Distance / 100.0) };
				}
			}
			else if (Hit.Distance < 6000.0 && FMath::Abs(Hit.ImpactNormal.Z) <= 0.3 && Hit.GetComponent() && Hit.GetComponent()->IsA<UStaticMeshComponent>())
			{
				if (Room > BestWall)
				{
					BestWall = Room;
					Wall = { true, At, FString::Printf(TEXT("on a wall (%s, %.1f m away)"), *GetNameSafe(Hit.GetActor()), Hit.Distance / 100.0) };
				}
			}
		}
	}
}

bool UBSCombatClickTest::UnitSpot(const UBSCombatComponent* Unit, FSpot& Out) const
{
	const APlayerController* Controller = GetController();
	const ACharacter* Hero = GetHero();
	const AActor* Body = Unit ? Unit->GetOwner() : nullptr;
	if (!Controller || !Body || !World.IsValid())
	{
		return false;
	}
	// Where the click's ray meets this body before any other.
	for (const double Up : { 0.0, 40.0, 80.0, -20.0 })
	{
		FVector2D At;
		FVector Origin;
		FVector Direction;
		if (!Controller->ProjectWorldLocationToScreen(Unit->GetUnitLocation() + FVector(0.0, 0.0, Up), At) || !Controller->DeprojectScreenPositionToWorld(At.X, At.Y, Origin, Direction))
		{
			continue;
		}
		FHitResult Hit;
		const FCollisionQueryParams Params(TEXT("BSCombatClickTest"), false, Hero);
		if (World->LineTraceSingleByObjectType(Hit, Origin, Origin + Direction * 20000.0, FCollisionObjectQueryParams(ECC_Pawn), Params) && Hit.GetActor() == Body)
		{
			Out = { true, At, FString::Printf(TEXT("on the body of %s"), *Unit->GetUnitName()) };
			return true;
		}
	}
	return false;
}

void UBSCombatClickTest::Click(const FSpot& Spot, const TCHAR* Button, float HoldSeconds)
{
	if (!Spot.bFound)
	{
		ActFault = TEXT("no such point in the picture");
		return;
	}
	ActWhat = FString::Printf(TEXT("a %s click at %.0f %.0f, %s"), Button, Spot.At.X, Spot.At.Y, *Spot.What);
	Console(FString::Printf(TEXT("BSCamPress %s %.0f %.0f"), Button, Spot.At.X, Spot.At.Y));
	ReleaseLater(Button, HoldSeconds);
}

void UBSCombatClickTest::ReleaseLater(const FString& Button, float Seconds)
{
	PendingRelease = Button;
	ReleaseDue = (World.IsValid() ? World->GetTimeSeconds() : 0.0) + Seconds;
}

void UBSCombatClickTest::Release(const FString& Button)
{
	// A watched cast must still be running when the click is let go.
	const UBSCombatComponent* Player = GetPlayer();
	bCastAtRelease = Player && bWatchCast && Player->IsCasting() && Player->GetCastSkillId() == CastSkill && CastEnded == 0;
	Console(FString::Printf(TEXT("BSCamRelease %s"), *Button));
	ReleaseFrame = GFrameCounter;
}

void UBSCombatClickTest::Console(const FString& Line) const
{
	if (APlayerController* Controller = GetController())
	{
		Controller->ConsoleCommand(Line, true);
	}
}

// ------------------------------------------------------------------------------------------------ what it hears

void UBSCombatClickTest::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Struck, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	if (bOn && bCountBlows && Source && Source == GetPlayer() && Struck == Other.Get())
	{
		++BlowsOnOther;
	}
	if (bOn && bWatchCast && Source && Source == GetPlayer() && Struck == Foe.Get() && SkillId == CastSkill)
	{
		++CastBlowsOnFoe;
	}
}

void UBSCombatClickTest::HandleLaunched(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile)
{
	if (bOn && bCountBlows && Source && Source == GetPlayer() && Target == Other.Get())
	{
		++LaunchesAtOther;
	}
}

void UBSCombatClickTest::HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float InSeconds)
{
	if (!bOn || Unit != GetPlayer())
	{
		return;
	}
	if (bWantAutoCast && !bPressing && World.IsValid())
	{
		bWantAutoCast = false;
		bWatchCast = true;
		CastSkill = SkillId;
		bCastByKey = false;
		CastEnded = 0;
		bCastCompleted = false;
		AutoCastClickAt = World->GetTimeSeconds() + 0.3;
	}
}

void UBSCombatClickTest::HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted)
{
	if (bOn && bWatchCast && Unit == GetPlayer() && SkillId == CastSkill)
	{
		++CastEnded;
		bCastCompleted = bCompleted;
	}
}

// ------------------------------------------------------------------------------------------------ small things

void UBSCombatClickTest::Say(bool bYes, const FString& What, const FString& Text)
{
	if (bYes)
	{
		++Yes;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest %s: yes, %s"), *What, *Text);
		return;
	}
	++No;
	Faults.AddUnique(What);
	if (bOldWay)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatClickTest %s: no (the old way), %s"), *What, *Text);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatClickTest %s: NO, %s"), *What, *Text);
	}
}

void UBSCombatClickTest::Picture(const FString& What)
{
	if (Pictures.IsEmpty())
	{
		return;
	}
	FString Name = What.Replace(TEXT(" "), TEXT("_")).Replace(TEXT("'"), TEXT(""));
	Name = FString::Printf(TEXT("%s_%02d_%s"), *Pictures, ++PictureCount, *Name);
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), Name + TEXT(".png"))), true, false);
}

UBSCombatComponent* UBSCombatClickTest::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

ACharacter* UBSCombatClickTest::GetHero() const
{
	const UBSCombatComponent* Player = GetPlayer();
	return Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
}

APlayerController* UBSCombatClickTest::GetController() const
{
	return World.IsValid() ? World->GetFirstPlayerController() : nullptr;
}

uint64 UBSCombatClickTest::GetClickFrame() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetLastClickFrame() : 0;
}

FString UBSCombatClickTest::TargetName() const
{
	const UBSCombatComponent* Player = GetPlayer();
	const UBSCombatComponent* Target = Player ? Player->GetTarget() : nullptr;
	return Target ? Target->GetUnitName() : FString(TEXT("none"));
}

// ------------------------------------------------------------------------------------------------ the test command

void UBSCombatCheats::BSCombatClickTest(const FString& Pictures, int32 QuitWhenDone, int32 OldWay)
{
	if ((Circle && Circle->IsOn()) || (ClickTest && ClickTest->IsOn()))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatClickTest: NO, a circle test or a click test runs already"));
		return;
	}
	if (!ClickTest)
	{
		ClickTest = NewObject<UBSCombatClickTest>(this);
	}
	ClickTest->Start(GetWorld(), Pictures, QuitWhenDone != 0, OldWay != 0);
}
