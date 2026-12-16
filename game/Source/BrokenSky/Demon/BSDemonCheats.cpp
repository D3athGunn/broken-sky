#include "BSDemonCheats.h"
#include "BSDemonSettings.h"
#include "Animation/AnimInstance.h"
#include "Engine/StaticMesh.h"
#include "BSDemonSubsystem.h"
#include "BSCombatBrain.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSHeroPawn.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSLoadingSubsystem.h"
#include "BSNet.h"
#include "BSNetTools.h"
#include "BSPlayerKeys.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectIterator.h"

namespace
{
	bool DemonCheatsRange(const FString& Value, float& OutMin, float& OutMax)
	{
		FString Low;
		FString High;
		if (Value.Split(TEXT(","), &Low, &High))
		{
			OutMin = FCString::Atof(*Low);
			OutMax = FCString::Atof(*High);
			return true;
		}
		OutMin = OutMax = FCString::Atof(*Value);
		return !Value.IsEmpty();
	}

	/** What a test's line delays every packet on purpose, one way (run_online.ps1 -Lag): 0 on a clean line. */
	float DemonCheatsLagMs()
	{
		float Lag = 0.f;
		FParse::Value(FCommandLine::Get(), TEXT("PktLag="), Lag);
		return FMath::Max(Lag, 0.f);
	}

	/** On a line that loses packets on purpose a lost word comes again once its receipt is missed, the delay there and back
	 *  later, and twice that when the second is lost too. 0 on a line that loses none. */
	float DemonCheatsLostWordMs()
	{
		return FBSNetTools::IsLineClean() ? 0.f : 2.f * (2.f * DemonCheatsLagMs() + 50.f);
	}

	/** A refusal's one word in the tests (BSDemonExpect refused <word>). */
	const TCHAR* DemonCheatsRefusalKey(EBSDemonRefusal Refusal)
	{
		switch (Refusal)
		{
		case EBSDemonRefusal::None: return TEXT("none");
		case EBSDemonRefusal::NoHero: return TEXT("nohero");
		case EBSDemonRefusal::Dead: return TEXT("dead");
		case EBSDemonRefusal::Far: return TEXT("far");
		case EBSDemonRefusal::Done: return TEXT("done");
		case EBSDemonRefusal::NotReady: return TEXT("notready");
		case EBSDemonRefusal::Rewarded: return TEXT("rewarded");
		case EBSDemonRefusal::NotThere: return TEXT("notthere");
		case EBSDemonRefusal::Busy: return TEXT("busy");
		case EBSDemonRefusal::Room: return TEXT("room");
		case EBSDemonRefusal::NothingOwed: return TEXT("nothingowed");
		}
		return TEXT("?");
	}
}

void UBSDemonCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSDemonCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSDemonCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

APawn* UBSDemonCheats::GetHero() const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!IBSHeroPawn::CharacterOf(Hero))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSDemon: the player has no hero"));
		return nullptr;
	}
	return Hero;
}

UBSDemonSubsystem* UBSDemonCheats::GetDemon() const
{
	UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(GetPlayerController());
	if (!Demon || !UBSDemonSubsystem::GetData().IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSDemon: no demon's quest in this world"));
		return nullptr;
	}
	return Demon;
}

void UBSDemonCheats::Verdict(const FString& Line, bool bPass) const
{
	if (bPass)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: PASS"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: FAIL"), *Line);
	}
}

void UBSDemonCheats::BSDemonList()
{
	UBSDemonSubsystem* Demon = GetDemon();
	if (!Demon)
	{
		return;
	}
	const FBSDemonData& D = UBSDemonSubsystem::GetData();
	const APawn* Hero = GetPlayerController() ? GetPlayerController()->GetPawn() : nullptr;
	for (int32 Index = 0; Index < D.Stones.Num(); ++Index)
	{
		const FBSDemonStone& Stone = D.Stones[Index];
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonList stone %d %s at %.0f %.0f %.0f yaw %.0f (%s), runes %.2f, %.0f m away"), Index + 1, *Stone.Id.ToString(), Stone.Location.X,
			Stone.Location.Y, Stone.Location.Z, Stone.Yaw, *Stone.Near, Demon->RuneGlowOf(Index), Hero ? FVector::Dist2D(Hero->GetActorLocation(), Stone.Location) / 100.0 : -1.0);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSDemonList pentagram at %.0f %.0f %.0f (radius %.0f cm), back stand at %.0f %.0f %.0f; arena at %.0f %.0f %.0f (radius %.0f cm), arrive at %.0f %.0f; %d pieces placed"),
		D.Pentagram.X, D.Pentagram.Y, D.Pentagram.Z, D.PentagramRadiusCm, D.BackStand.X, D.BackStand.Y, D.BackStand.Z, D.Arena.X, D.Arena.Y, D.Arena.Z, D.ArenaRadiusCm, D.ArenaArrive.X,
		D.ArenaArrive.Y, Demon->CountPlaced());
	UE_LOG(LogBrokenSky, Display, TEXT("BSDemonList: %s"), *Demon->Describe(Hero));
}

void UBSDemonCheats::BSDemonGo(const FString& Where, float Metres, float Turn)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	ACharacter* Body = IBSHeroPawn::CharacterOf(Hero);
	if (!Body)
	{
		return;
	}
	const FBSDemonData& D = UBSDemonSubsystem::GetData();
	FVector Point = FVector::ZeroVector;
	FVector Look = FVector::ZeroVector;
	const FString Word = Where.ToLower();
	if (Word.StartsWith(TEXT("stone")))
	{
		const int32 Index = FCString::Atoi(*Word.RightChop(5)) - 1;
		if (!D.Stones.IsValidIndex(Index))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSDemonGo %s: no such stone"), *Where);
			return;
		}
		// The carved face is the stone's +X side (Tools/Demon/make_demon.py turns it to the way one comes).
		const FVector Face = FRotator(0.f, D.Stones[Index].Yaw + Turn, 0.f).Vector();
		Point = D.Stones[Index].Location + Face * Metres * 100.f;
		Look = D.Stones[Index].Location;
	}
	else if (Word == TEXT("pentagram") || Word == TEXT("centre"))
	{
		const FVector Out = FRotator(0.f, D.PentagramYaw + Turn, 0.f).Vector();
		Point = D.Pentagram + (Word == TEXT("centre") ? FVector::ZeroVector : Out * Metres * 100.f);
		Look = Word == TEXT("centre") ? D.Pentagram + FRotator(0.f, D.BackYaw, 0.f).Vector() * 500.f : D.Pentagram;
	}
	else if (Word == TEXT("arena") || Word == TEXT("portal"))
	{
		Point = Word == TEXT("arena") ? D.ArenaArrive : D.Arena + FRotator(0.f, Turn, 0.f).Vector() * Metres * 100.f;
		Look = Word == TEXT("arena") ? D.Arena : D.Arena;
		if (Word == TEXT("portal") && Metres <= 0.01f)
		{
			Look = D.ArenaArrive;
		}
	}
	else if (Word == TEXT("edge"))
	{
		// So many metres from the arena's middle on the bearing Turn, facing straight out (the wall's tests).
		const FVector Out = FRotator(0.f, Turn, 0.f).Vector();
		Point = D.Arena + Out * Metres * 100.f;
		Look = Point + Out * 500.f;
	}
	else if (Word == TEXT("demon"))
	{
		const ACharacter* It = Demon->GetDemonBody();
		if (!It)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSDemonGo demon: he is not in the arena"));
			return;
		}
		// So many metres from him, Turn degrees off his front, and always on the arena's floor: he chases the hero, and
		// 14 m in front of a demon near the edge was off the floor, where the arena sends a hero home (demon-001's test).
		// Off the floor: the other side (Turn the other way), then from him towards the arena's middle (turned by Turn,
		// then not turned); the first of those that stands on the floor, 2 m in from its edge.
		const FVector From = It->GetActorLocation();
		const double Reach = Metres * 100.0;
		const double Inside = FMath::Max(100.0, static_cast<double>(D.ArenaRadiusCm) - 200.0);
		const float Front = It->GetActorRotation().Yaw;
		const float Middle = static_cast<float>((D.Arena - From).Rotation().Yaw);
		const float Tries[] = {Front + Turn, Front - Turn, Middle + Turn, Middle};
		const TCHAR* Names[] = {TEXT("as asked"), TEXT("the other side"), TEXT("towards the middle, turned"), TEXT("towards the middle")};
		int32 Chosen = 3;
		for (int32 Try = 0; Try < 4; ++Try)
		{
			const FVector At = From + FRotator(0.f, Tries[Try], 0.f).Vector() * Reach;
			if (FVector::Dist2D(At, D.Arena) <= Inside)
			{
				Chosen = Try;
				break;
			}
		}
		Point = From + FRotator(0.f, Tries[Chosen], 0.f).Vector() * Reach;
		Look = From;
		if (Chosen > 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSDemonGo demon: %.1f m at %.0f degrees would leave the floor; %s"), Metres, Turn, Names[Chosen]);
		}
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSDemonGo %s: stone1 to stone5, pentagram, centre, arena, portal, edge or demon"), *Where);
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("BSDemonGo"), false, Hero);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Point + FVector(0.0, 0.0, 2000.0), Point - FVector(0.0, 0.0, 3000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		Point.Z = Hit.ImpactPoint.Z;
	}
	const float Half = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector To = Look - Point;
	const float Yaw = To.SizeSquared2D() > 1.0 ? static_cast<float>(To.Rotation().Yaw) : 0.f;
	Body->SetActorLocation(Point + FVector(0.0, 0.0, Half + 4.0), false, nullptr, ETeleportType::TeleportPhysics);
	Body->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	if (IBSHeroPawn* Facing = Cast<IBSHeroPawn>(Body))
	{
		Facing->SetFacingYaw(Yaw);
	}
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.f));
	}
	Body->GetCharacterMovement()->StopMovementImmediately();
	UE_LOG(LogBrokenSky, Display, TEXT("BSDemonGo %s: at %.0f %.0f %.0f, facing %.0f"), *Where, Point.X, Point.Y, Point.Z, Yaw);
}

void UBSDemonCheats::BSDemonUse()
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (!Hero)
	{
		return;
	}
	FName Id;
	int32 Point = -1;
	FString Words;
	double Score = 0.0;
	if (!Demon->GetReach(Hero, Id, Point, Words, Score))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSDemonUse: nothing of the demon's in his reach: FAIL"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSDemonUse: '%s' (%s, point %d)"), *Words, *Id.ToString(), Point);
	Demon->Use(Hero, Id, Point);
}

void UBSDemonCheats::BSDemonPress(const FString& Stone)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (!Hero)
	{
		return;
	}
	const FBSDemonData& D = UBSDemonSubsystem::GetData();
	const int32 Number = FCString::Atoi(*Stone);
	const FName Id = D.Stones.IsValidIndex(Number - 1) ? D.Stones[Number - 1].Id : FName(*Stone);
	UE_LOG(LogBrokenSky, Display, TEXT("BSDemonPress %s"), *Id.ToString());
	Demon->Press(Hero, Id);
}

void UBSDemonCheats::BSDemonSet(int32 Stones, int32 Rewarded, int32 Owed)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (Hero && !UBSDemonSubsystem::SendTest(Hero, 0, Stones, Rewarded, Owed))
	{
		Demon->RunTest(Hero, 0, Stones, Rewarded, Owed, 0.f);
	}
}

void UBSDemonCheats::BSDemonSummon()
{
	if (UBSDemonSubsystem* Demon = GetDemon())
	{
		Demon->Summon(GetHero());
	}
}

void UBSDemonCheats::BSDemonBack()
{
	if (UBSDemonSubsystem* Demon = GetDemon())
	{
		Demon->GoBack(GetHero());
	}
}

void UBSDemonCheats::BSDemonChoose(int32 Choice)
{
	if (UBSDemonSubsystem* Demon = GetDemon())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonChoose %d"), Choice);
		Demon->Choose(GetHero(), Choice);
	}
}

void UBSDemonCheats::BSDemonRise()
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (Hero && !UBSDemonSubsystem::SendTest(Hero, 2))
	{
		Demon->RunTest(Hero, 2, 0, 0, 0, 0.f);
	}
}

void UBSDemonCheats::BSDemonReset()
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (Hero && !UBSDemonSubsystem::SendTest(Hero, 3))
	{
		Demon->RunTest(Hero, 3, 0, 0, 0, 0.f);
	}
}

void UBSDemonCheats::BSDemonHealth(float Share)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (!Hero || UBSDemonSubsystem::SendTest(Hero, 1, 0, 0, 0, Share))
	{
		return;
	}
	if (!Demon->SetDemonHealthShare(Share, Hero))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSDemonHealth: no demon where the rules run"));
	}
}

void UBSDemonCheats::BSDemonMark()
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (Hero && !UBSDemonSubsystem::SendTest(Hero, 4))
	{
		Demon->RunTest(Hero, 4, 0, 0, 0, 0.f);
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonMark: his blows' record is cleared"));
	}
}

void UBSDemonCheats::BSDemonWall(int32 On)
{
	UBSDemonSubsystem* Demon = GetDemon();
	if (!Demon)
	{
		return;
	}
	if (On != 0)
	{
		Demon->SetWallWatch(true);
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonWall 1: watching the arena's wall (its face %.0f cm from the middle)"), UBSDemonSubsystem::GetWallInnerCm());
		return;
	}
	UBSDemonSubsystem::FWallWatch Was = Demon->GetWallWatch();
	Was.bOn = false;
	Demon->KeepWallWatch(Was);
	UE_LOG(LogBrokenSky, Display, TEXT("BSDemonWall 0: %s"), *UBSDemonSubsystem::DescribeWallWatch(Was, Demon->CountWallNet()));
}

void UBSDemonCheats::BSDemonWallServer(int32 On)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (Hero && !UBSDemonSubsystem::SendTest(Hero, 6, On))
	{
		Demon->RunTest(Hero, 6, On, 0, 0, 0.f);
	}
}

void UBSDemonCheats::BSDemonThrow(float Cm, int32 Out)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (Hero && !UBSDemonSubsystem::SendTest(Hero, 5, Out, 0, 0, Cm))
	{
		Demon->RunTest(Hero, 5, Out, 0, 0, Cm);
	}
}

void UBSDemonCheats::BSDemonMeasure(int32 On)
{
	if (UBSDemonSubsystem* Demon = GetDemon())
	{
		Demon->SetMeasuring(On != 0);
	}
}

void UBSDemonCheats::BSDemonMeasured()
{
	if (const UBSDemonSubsystem* Demon = GetDemon())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonMeasured: %s"), *Demon->DescribeMeasure());
	}
}

void UBSDemonCheats::BSDemonCloseRiddle()
{
	if (UBSDemonSubsystem* Demon = GetDemon())
	{
		Demon->CloseRiddle();
	}
}

void UBSDemonCheats::BSDemonWait(int32 Arrivals, int32 Returns, float Most)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Hero || !Keys)
	{
		Verdict(FString::Printf(TEXT("BSDemonWait %d %d: no hero or no script here"), Arrivals, Returns), false);
		return;
	}
	const TWeakObjectPtr<APawn> WeakHero(Hero);
	const TWeakObjectPtr<const UBSLoadingSubsystem> Loading(UBSLoadingSubsystem::Get(Hero));
	auto Done = [WeakHero, Loading, Arrivals, Returns]()
	{
		if (!WeakHero.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSDemonWait: the hero is gone: FAIL"));
			return true;
		}
		// (A hero who has never been near the quest has no part: no arrival, no return, no trip.)
		const UBSDemonComponent* Part = UBSDemonSubsystem::FindComponent(WeakHero.Get());
		const int32 Came = Part ? Part->Arrivals : 0;
		const int32 Left = Part ? Part->Returns : 0;
		return Came >= Arrivals && Left >= Returns && !(Part && Part->bTripping) && !(Loading.IsValid() && Loading->IsUp());
	};
	const FString What = FString::Printf(TEXT("%d arrivals in the arena, %d returns, no trip under way and no loading screen"), Arrivals, Returns);
	Keys->HoldTestUntil(Done, 0.01f, FMath::Max(Most, 1.f), What,
		[What, Most, WeakHero]()
		{
			const UBSDemonComponent* Part = UBSDemonSubsystem::FindComponent(WeakHero.Get());
			UE_LOG(LogBrokenSky, Error, TEXT("BSDemonWait: %s: not within %.0f s (%d arrivals, %d returns, tripping %d; the script went on): FAIL"), *What, Most, Part ? Part->Arrivals : -1,
				Part ? Part->Returns : -1, Part && Part->bTripping ? 1 : 0);
		});
}

void UBSDemonCheats::BSDemonWaitAbility(FName Ability, float Most, const FString& Phase)
{
	UBSDemonSubsystem* Demon = GetDemon();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Demon || !Keys || Ability.IsNone())
	{
		Verdict(FString::Printf(TEXT("BSDemonWaitAbility %s: no demon, no script or no ability"), *Ability.ToString()), false);
		return;
	}
	const TWeakObjectPtr<UBSDemonSubsystem> WeakDemon(Demon);
	const bool bAfter = Phase.Equals(TEXT("after"), ESearchCase::IgnoreCase);
	// ("after": the ability is shown past its blow, or its count of blows has gone up since this wait began: an ability
	// whose blow fells its target may never be shown past its blow on a client.)
	// (The count is taken when the wait begins, and again from any other body that comes while it waits: a body of a
	// new fight counts anew.)
	struct FBase
	{
		TWeakObjectPtr<const ACharacter> Body;
		uint8 Blows = 0;
	};
	TSharedRef<FBase> Base = MakeShared<FBase>();
	if (const IBSCombatBrain* Now = Cast<IBSCombatBrain>(Demon->GetDemonBody()))
	{
		Base->Body = Demon->GetDemonBody();
		Base->Blows = Now->GetAbilityBlows(Ability);
	}
	auto Done = [WeakDemon, Ability, bAfter, Base]()
	{
		const UBSDemonSubsystem* Self = WeakDemon.Get();
		const ACharacter* Body = Self ? Self->GetDemonBody() : nullptr;
		const IBSCombatBrain* Brain = Cast<IBSCombatBrain>(Body);
		if (!Brain)
		{
			return false;
		}
		if (Base->Body.Get() != Body)
		{
			Base->Body = Body;
			Base->Blows = Brain->GetAbilityBlows(Ability);
		}
		else if (bAfter && Brain->GetAbilityBlows(Ability) != Base->Blows)
		{
			return true;
		}
		return Brain->GetAbilityId() == Ability && Brain->GetAbilityPhase() == (bAfter ? EBSRushPhase::Recover : EBSRushPhase::Tell);
	};
	const FString What = (bAfter ? FString(TEXT("the end of the demon's wind-up of ")) : FString(TEXT("the demon's wind-up of "))) + Ability.ToString();
	Keys->HoldTestUntil(Done, 0.01f, FMath::Max(Most, 1.f), What,
		[What, Most]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSDemonWaitAbility: %s: not within %.0f s (the script went on): FAIL"), *What, Most);
		});
}

void UBSDemonCheats::BSDemonTips(const FString& Shot)
{
	UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(this);
	APlayerController* Controller = GetPlayerController();
	if (!Demon || !Controller)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSDemonTips: no demon or no player"));
		return;
	}
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);
	FVector CameraAt;
	FRotator CameraTurn;
	Controller->GetPlayerViewPoint(CameraAt, CameraTurn);
	auto Screen = [Controller](const FVector& At)
	{
		FVector2D Out(-1.0, -1.0);
		Controller->ProjectWorldLocationToScreen(At, Out, false);
		return Out;
	};
	for (int32 Index = 0; Index < 5; ++Index)
	{
		FVector Tip;
		FVector Fire;
		const bool bFire = Demon->GetStarPoint(Index, Tip, Fire);
		const FVector2D T = Screen(Tip);
		const FVector2D E = Screen(Tip + FVector(100.0, 0.0, 0.0));
		const FVector2D S = Screen(Tip + FVector(0.0, 100.0, 0.0));
		const FVector2D U = Screen(Tip + FVector(0.0, 0.0, 100.0));
		const FVector2D F = bFire ? Screen(Fire) : FVector2D(-1.0, -1.0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonTips %s %d: screen %d %d; tip %.1f %.1f; east %.1f %.1f; south %.1f %.1f; up %.1f %.1f; fire %.1f %.1f; tip_cm %.0f %.0f %.0f; fire_off_cm %.1f; camera %.0f %.0f %.0f pitch %.1f yaw %.1f"),
			*Shot, Index, Width, Height, T.X, T.Y, E.X, E.Y, S.X, S.Y, U.X, U.Y, F.X, F.Y, Tip.X, Tip.Y, Tip.Z,
			bFire ? FVector::Dist2D(Fire, Tip) : -1.0, CameraAt.X, CameraAt.Y, CameraAt.Z, CameraTurn.Pitch, CameraTurn.Yaw);
	}
}

void UBSDemonCheats::BSDemonSurveyGround(const FString& Name, float X, float Y, float HalfM, float StepM)
{
	if (UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(this))
	{
		const FString Path = Demon->SurveyGround(Name, X, Y, HalfM, StepM);
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonSurveyGround %s: %s"), *Name, Path.IsEmpty() ? TEXT("FAILED") : *Path);
	}
}

void UBSDemonCheats::BSDemonFloorLook(const FString& Look, const FString& Size, float Paint, float Glow)
{
	if (UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(this))
	{
		// (First the look, then its line: a log that is silenced must not leave the look undone.)
		const FString Done = Demon->TryFloorLook(Look, Size, Paint, Glow);
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonFloorLook: %s"), *Done);
	}
}

void UBSDemonCheats::BSDemonFloorAgain()
{
	if (UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(this))
	{
		Demon->MakeFloorAgain();
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonFloorAgain: the floor made again (%s)"), UBSDemonSubsystem::PhaseWord(Demon->GetPhase()));
	}
}

void UBSDemonCheats::BSDemonFiresShown(int32 On)
{
	if (UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(this))
	{
		const int32 Fires = Demon->ShowPointFires(On != 0, On == 1);
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonFiresShown %d: %d fires"), On, Fires);
	}
}

void UBSDemonCheats::BSDemonWaitPhase(const FString& Phase, float Most)
{
	UBSDemonSubsystem* Demon = GetDemon();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Demon || !Keys || Phase.IsEmpty())
	{
		Verdict(FString::Printf(TEXT("BSDemonWaitPhase %s: no demon, no script or no phase"), *Phase), false);
		return;
	}
	const TWeakObjectPtr<UBSDemonSubsystem> WeakDemon(Demon);
	auto Done = [WeakDemon, Phase]()
	{
		const UBSDemonSubsystem* Self = WeakDemon.Get();
		return Self && Phase.Equals(UBSDemonSubsystem::PhaseWord(Self->GetPhase()), ESearchCase::IgnoreCase);
	};
	const FString What = FString::Printf(TEXT("the fight's phase %s"), *Phase);
	Keys->HoldTestUntil(Done, 0.01f, FMath::Max(Most, 1.f), What,
		[What, Most, WeakDemon]()
		{
			const UBSDemonSubsystem* Self = WeakDemon.Get();
			UE_LOG(LogBrokenSky, Error, TEXT("BSDemonWaitPhase: %s: not within %.0f s (it is %s; the script went on): FAIL"), *What, Most,
				Self ? UBSDemonSubsystem::PhaseWord(Self->GetPhase()) : TEXT("unknown"));
		});
}

void UBSDemonCheats::BSDemonExpect(const FString& What, const FString& Value)
{
	UBSDemonSubsystem* Demon = GetDemon();
	APawn* Hero = Demon ? GetHero() : nullptr;
	if (!Hero)
	{
		Verdict(FString::Printf(TEXT("BSDemonExpect %s %s: no hero or no demon"), *What, *Value), false);
		return;
	}
	const UBSDemonComponent* Part = UBSDemonSubsystem::FindComponent(Hero);
	const ABSCreature* Body = Demon->GetDemon();
	const UBSCombatComponent* DemonCombat = Body ? Body->GetCombat() : nullptr;
	const UBSUISubsystem* UI = UBSUISubsystem::Get(Hero);
	const UBSDemonSettings* Settings = UBSDemonSettings::Get();
	const int32 Number = FCString::Atoi(*Value);
	float Min = 0.f;
	float Max = 0.f;
	FString Is;
	bool bPass = false;
	auto Flag = [&Is, &bPass, Number](const TCHAR* Name, bool bOn)
	{
		Is = FString::Printf(TEXT("%s %d"), Name, bOn ? 1 : 0);
		bPass = bOn == (Number != 0);
	};
	// (An effect is made only where the game draws: a run without a window, -NullRHI, has none to look for. It is not asked
	// there, and the line says so: a run in a window has to.)
	bool bNotAsked = false;
	auto Unseen = [&bNotAsked]() { bNotAsked = !FApp::CanEverRender(); };
	auto InRange = [&Is, &bPass, &Value, &Min, &Max](const TCHAR* Name, float Now)
	{
		DemonCheatsRange(Value, Min, Max);
		Is = FString::Printf(TEXT("%s %.3f"), Name, Now);
		bPass = Now >= Min - 0.001f && Now <= Max + 0.001f;
	};
	const FString Word = What.ToLower();
	if (Word == TEXT("stones"))
	{
		const int32 Count = Part ? Part->CountStones() : 0;
		Is = FString::Printf(TEXT("%d stones"), Count);
		bPass = Count == Number;
	}
	else if (Word == TEXT("rewarded")) { Flag(TEXT("rewarded"), Part && Part->bRewarded); }
	else if (Word == TEXT("owed")) { Flag(TEXT("owed"), Part && Part->bOwed); }
	else if (Word == TEXT("inarena")) { Flag(TEXT("in the arena"), Part && Part->bInArena); }
	else if (Word == TEXT("tripping")) { Flag(TEXT("tripping"), Part && Part->bTripping); }
	else if (Word == TEXT("arrivals"))
	{
		Is = FString::Printf(TEXT("%d arrivals"), Part ? Part->Arrivals : 0);
		bPass = (Part ? Part->Arrivals : 0) == Number;
	}
	else if (Word == TEXT("returns"))
	{
		Is = FString::Printf(TEXT("%d returns"), Part ? Part->Returns : 0);
		bPass = (Part ? Part->Returns : 0) == Number;
	}
	else if (Word == TEXT("phase"))
	{
		Is = FString::Printf(TEXT("the phase %s (%.1f s)"), UBSDemonSubsystem::PhaseWord(Demon->GetPhase()), Demon->GetPhaseSeconds());
		bPass = Value.Equals(UBSDemonSubsystem::PhaseWord(Demon->GetPhase()), ESearchCase::IgnoreCase);
	}
	else if (Word == TEXT("untouchable")) { Flag(TEXT("untouchable"), DemonCombat && DemonCombat->IsEvading()); }
	else if (Word == TEXT("held")) { Flag(TEXT("held by the script"), Body && Body->IsScriptHeld()); }
	else if (Word == TEXT("foe"))
	{
		// He fights a living hero (1), or has no foe at all (0), as this machine has his unit: his body's, which every
		// machine has (GetDemon is the creature where the rules run only). Either needs his unit here: with no body or
		// no unit come to this machine nothing is known of his foe, and the check fails.
		const UBSCombatComponent* Seen = UBSCombatSubsystem::GetCombatOf(Demon->GetDemonBody());
		const UBSCombatComponent* Foe = Seen ? Seen->GetTarget() : nullptr;
		const bool bLivingHero = Foe && !Foe->IsDead() && Foe->GetCreatureId().IsNone();
		Is = !Seen ? FString(TEXT("his unit is not on this machine"))
			: FString::Printf(TEXT("his foe %s%s"), Foe ? *Foe->GetUnitName() : TEXT("none"), !Foe ? TEXT("") : bLivingHero ? TEXT(", a living hero") : TEXT(", not a living hero"));
		bPass = Seen && (Number != 0 ? bLivingHero : !Foe);
	}
	else if (Word == TEXT("demonhealth")) { InRange(TEXT("his health's share"), DemonCombat ? DemonCombat->GetHealthShare() : -1.f); }
	else if (Word == TEXT("prompt"))
	{
		const FString Prompt = UI ? UI->GetModel().PromptText : FString();
		Is = FString::Printf(TEXT("the prompt \"%s\""), *Prompt);
		bPass = Value.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? Prompt.IsEmpty() : Prompt == Value;
	}
	else if (Word == TEXT("refused"))
	{
		// "key" or "key,new": with new, that refusal must have come since the last refusal check (not one left from
		// before: a press that was taken leaves the last refusal as it was).
		const EBSDemonRefusal Last = Part ? static_cast<EBSDemonRefusal>(Part->LastRefusal) : EBSDemonRefusal::None;
		FString Key = Value, Fresh;
		const bool bNew = Value.Split(TEXT(","), &Key, &Fresh) && Fresh.Equals(TEXT("new"), ESearchCase::IgnoreCase);
		const int32 SerialNow = Part ? Part->RefusalSerial : 0;
		Is = FString::Printf(TEXT("the last refusal %s ('%s'), the %d. refusal (%d at the last refusal check)"), DemonCheatsRefusalKey(Last), UBSDemonSubsystem::RefusalWord(Last),
			SerialNow, RefusalSerialSeen);
		bPass = Key.Equals(DemonCheatsRefusalKey(Last), ESearchCase::IgnoreCase) && (!bNew || SerialNow > RefusalSerialSeen);
		RefusalSerialSeen = SerialNow;
	}
	else if (Word == TEXT("riddle")) { Flag(TEXT("the question marks' window"), Demon->IsRiddleOpen()); }
	else if (Word == TEXT("choice")) { Flag(TEXT("the choice's window"), Demon->IsChoiceOpen()); }
	else if (Word == TEXT("omen")) { Flag(TEXT("the red notice"), FPlatformTime::Seconds() - Demon->GetOmenStart() < Settings->OmenSeconds); }
	else if (Word == TEXT("fires"))
	{
		Is = FString::Printf(TEXT("%d fires on the pentagram"), Demon->CountPointFires());
		bPass = Demon->CountPointFires() == Number;
		Unseen();
	}
	else if (Word == TEXT("ready")) { Flag(TEXT("the pentagram's glow"), Demon->IsReadyGlowShown()); }
	else if (Word == TEXT("runes"))
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const int32 Index = Parts.Num() > 0 ? FCString::Atoi(*Parts[0]) - 1 : -1;
		Min = Parts.Num() > 1 ? FCString::Atof(*Parts[1]) : 0.f;
		Max = Parts.Num() > 2 ? FCString::Atof(*Parts[2]) : Min;
		const float Glow = Demon->RuneGlowOf(Index);
		Is = FString::Printf(TEXT("stone %d's runes at %.2f"), Index + 1, Glow);
		bPass = Glow >= Min - 0.001f && Glow <= Max + 0.001f;
	}
	else if (Word == TEXT("clear"))
	{
		// Nothing stands through a stone (within the data's stone_clear_cm of its middle: 1.2 m at its first size, grown
		// with it, and Value cm more) or the pentagram (its paint and Value cm more): each piece logged with what is nearest.
		const FBSDemonData& D = UBSDemonSubsystem::GetData();
		const float Margin = FCString::Atof(*Value);
		int32 Blocked = 0;
		for (int32 Index = 0; Index <= D.Stones.Num(); ++Index)
		{
			const bool bStone = D.Stones.IsValidIndex(Index);
			const FVector At = bStone ? D.Stones[Index].Location : D.Pentagram;
			const float Radius = (bStone ? D.StoneClearCm : D.PentagramRadiusCm) + Margin;
			FString InTheWay;
			FString Over;
			float Nearest = -1.f;
			const int32 Count = Demon->CountInTheWay(At, Radius, InTheWay, Nearest, &Over);
			Blocked += Count > 0 ? 1 : 0;
			UE_LOG(LogBrokenSky, Display, TEXT("BSDemonExpect clear: %s: %d in the way within %.0f cm%s%s; the nearest thing %.0f cm beyond it; crowns over it: %s"),
				bStone ? *D.Stones[Index].Id.ToString() : TEXT("pentagram"), Count, Radius, Count ? TEXT(": ") : TEXT(""), *InTheWay,
				Nearest < 0.f ? -1.f : Nearest - Radius, Over.IsEmpty() ? TEXT("none") : *Over);
		}
		Is = FString::Printf(TEXT("%d of %d pieces with something in the way"), Blocked, D.Stones.Num() + 1);
		bPass = Blocked == 0 && D.Stones.Num() == 5;
	}
	else if (Word == TEXT("seated"))
	{
		// "margin,scale" (demon-stones-001): each stone drawn at that scale on all three axes, as the data says; the widest
		// point of its foot on every bearing at least margin cm under the landscape over it, so no edge of it stands over
		// the ground; and its collision where its mesh is (level lines towards its carved face and its widest side, 40
		// and 140 cm over the ground at its middle, a hero's height, meet its collision within 20 cm or a fifth of where
		// they meet its drawn triangles) and blocking a hero's moves.
		const FBSDemonData& D = UBSDemonSubsystem::GetData();
		FString MarginWord, ScaleWord;
		if (!Value.Split(TEXT(","), &MarginWord, &ScaleWord))
		{
			MarginWord = Value;
		}
		const float Margin = FCString::Atof(*MarginWord);
		const float Want = ScaleWord.IsEmpty() ? D.StoneScale : FCString::Atof(*ScaleWord);
		int32 Bad = 0;
		// The outline's frame against the mesh's own: its farthest reach to +X, -X, +Y and -Y must be the mesh's box's
		// sides (the outline comes from Blender, whose y is Unreal's -y: a mirrored outline would put the reach and the seat
		// on the wrong sides; the stone is narrow before its carved face, +X, and deep behind it).
		FBox Box(ForceInit);
		if (const UStaticMesh* StoneMesh = LoadObject<UStaticMesh>(nullptr, *UBSDemonSettings::Get()->StoneMesh.ToString()))
		{
			Box = StoneMesh->GetBoundingBox();
		}
		double MostX = -1e9, LeastX = 1e9, MostY = -1e9, LeastY = 1e9;
		int32 Widest = 0;
		for (int32 K = 0; K < D.StoneOutlineCm.Num(); ++K)
		{
			const double Angle = FMath::DegreesToRadians(360.0 * K / D.StoneOutlineCm.Num());
			MostX = FMath::Max(MostX, D.StoneOutlineCm[K] * FMath::Cos(Angle));
			LeastX = FMath::Min(LeastX, D.StoneOutlineCm[K] * FMath::Cos(Angle));
			MostY = FMath::Max(MostY, D.StoneOutlineCm[K] * FMath::Sin(Angle));
			LeastY = FMath::Min(LeastY, D.StoneOutlineCm[K] * FMath::Sin(Angle));
			Widest = D.StoneOutlineCm[K] > D.StoneOutlineCm[Widest] ? K : Widest;
		}
		const bool bFrame = Box.IsValid && FMath::Abs(MostX - Box.Max.X) <= 10.0 && FMath::Abs(LeastX - Box.Min.X) <= 10.0
			&& FMath::Abs(MostY - Box.Max.Y) <= 10.0 && FMath::Abs(LeastY - Box.Min.Y) <= 10.0;
		Bad += bFrame ? 0 : 1;
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonExpect seated: the outline reaches %.0f to %.0f cm in x and %.0f to %.0f cm in y; the mesh's box %.0f to %.0f and %.0f to %.0f: %s"),
			LeastX, MostX, LeastY, MostY, Box.Min.X, Box.Max.X, Box.Min.Y, Box.Max.Y, bFrame ? TEXT("the same frame") : TEXT("NOT THE SAME FRAME"));
		const float WidestDeg = D.StoneOutlineCm.Num() > 0 ? 360.f * Widest / D.StoneOutlineCm.Num() : 0.f;
		for (int32 Index = 0; Index < D.Stones.Num(); ++Index)
		{
			float Least = 0.f, Bearing = 0.f;
			FVector Scale = FVector::ZeroVector;
			const bool bMeasured = Demon->MeasureStoneSeat(Index, Least, Bearing, Scale);
			const bool bScale = Scale.Equals(FVector(Want), 0.01) && FMath::IsNearlyEqual(D.StoneScale, Want, 0.01f);
			// Four level lines: before its carved face and on its widest side, low and high on a hero.
			bool bCollides = true;
			FString Probes;
			for (const float Side : {0.f, WidestDeg})
			{
				for (const float Over : {40.f, 140.f})
				{
					float Collision = 0.f, Drawn = 0.f;
					bool bBlocks = false;
					const bool bProbed = Demon->ProbeStoneCollision(Index, Side, Over, Collision, Drawn, bBlocks);
					const bool bHere = bProbed && bBlocks && FMath::Abs(Collision - Drawn) <= FMath::Max(20.f, 0.2f * Drawn);
					bCollides &= bHere;
					Probes += FString::Printf(TEXT("%s%.0f degrees %.0f cm up: %s"), Probes.IsEmpty() ? TEXT("") : TEXT(", "), Side, Over,
						bProbed ? *FString::Printf(TEXT("collision %.0f, drawn %.0f, blocking %s%s"), Collision, Drawn, bBlocks ? TEXT("yes") : TEXT("no"), bHere ? TEXT("") : TEXT(" NO"))
							: TEXT("NOT PROBED"));
				}
			}
			const bool bSeated = bMeasured && Least >= Margin && bScale && bCollides;
			Bad += bSeated ? 0 : 1;
			UE_LOG(LogBrokenSky, Display, TEXT("BSDemonExpect seated: %s at %.2f %.2f %.2f times its mesh (the data %.2f); its foot's widest edge at least %.1f cm under the landscape on %d bearings (the least at %.0f degrees from its face)%s; its collision (cm from its middle): %s"),
				*D.Stones[Index].Id.ToString(), Scale.X, Scale.Y, Scale.Z, D.StoneScale, Least, D.StoneFootCm.Num(), Bearing,
				bMeasured ? TEXT("") : TEXT(" (NOT MEASURED: no stone, no foot in the data, or the landscape under it not loaded)"), *Probes);
		}
		Is = FString::Printf(TEXT("%d of %d stones not at %.2f times, with an edge less than %.0f cm in the ground, or with their collision elsewhere"), Bad, D.Stones.Num(), Want, Margin);
		bPass = Bad == 0 && D.Stones.Num() == 5;
	}
	else if (Word == TEXT("stonereach") || Word == TEXT("gap"))
	{
		// "stonereach bearing,cm" (demon-stones-001): each stone's reach towards a point on that bearing from its carved face
		// is cm (within 0.5), whatever its yaw: the outline's steps between its bearings and past 360 degrees. (It was
		// "reach" until 9 Dec 2026, and was taken before the blows' own "reach skill,cm" further down, which demon_fight
		// asks: that check read "ab_demon_stomp" as a bearing of 0 and failed.)
		// "gap bearing,metres,cm": a point that far from each stone's middle on that bearing stands cm outside its reach,
		// measured to the reach's nearest edge (within 1 cm): the server's slack is taken from this.
		const FBSDemonData& D = UBSDemonSubsystem::GetData();
		const bool bGap = Word == TEXT("gap");
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() != (bGap ? 3 : 2) || D.Stones.Num() == 0)
		{
			Is = bGap ? TEXT("not bearing,metres,cm") : TEXT("not bearing,cm");
		}
		else
		{
			const double Bearing = FCString::Atod(*Parts[0]);
			const double Metres = bGap ? FCString::Atod(*Parts[1]) : 1.0;
			const float Want = FCString::Atof(*Parts.Last());
			const float Allowed = bGap ? 1.f : 0.5f;
			int32 Off = 0;
			float Worst = 0.f;
			FString Each;
			for (int32 Index = 0; Index < D.Stones.Num(); ++Index)
			{
				const FBSDemonStone& Stone = D.Stones[Index];
				const FVector At = Stone.Location + FRotator(0.f, Stone.Yaw + static_cast<float>(Bearing), 0.f).Vector() * Metres * 100.0;
				const float Got = bGap ? D.StoneGapTo(Index, At) : D.StoneReachTowards(Index, At);
				Worst = FMath::Max(Worst, FMath::Abs(Got - Want));
				Off += FMath::Abs(Got - Want) > Allowed ? 1 : 0;
				Each += FString::Printf(TEXT("%s%.1f (yaw %.1f)"), Each.IsEmpty() ? TEXT("") : TEXT(", "), Got, Stone.Yaw);
			}
			Is = FString::Printf(TEXT("%s at %.1f degrees from the carved face%s: %s cm; %d of %d off %.1f by more than %.1f"),
				bGap ? TEXT("outside the reach") : TEXT("the reach"), Bearing, bGap ? *FString::Printf(TEXT(" and %.2f m out"), Metres) : TEXT(""),
				*Each, Off, D.Stones.Num(), Want, Allowed);
			bPass = Off == 0 && D.Stones.Num() == 5;
		}
	}
	else if (Word == TEXT("stand"))
	{
		// "stoneN,metres,turn,cm" (demon-stones-001): he stands within cm (flat) of the spot "BSDemonGo stoneN metres turn"
		// names. Online, after a test's word to the server put him there (BSNetPlace): his own client has him where the
		// server put him, so a press asked next is asked from there.
		const FBSDemonData& D = UBSDemonSubsystem::GetData();
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const int32 Index = Parts.Num() == 4 && Parts[0].StartsWith(TEXT("stone")) ? FCString::Atoi(*Parts[0].RightChop(5)) - 1 : INDEX_NONE;
		if (!D.Stones.IsValidIndex(Index))
		{
			Is = TEXT("not stoneN,metres,turn,cm");
		}
		else
		{
			const FBSDemonStone& Stone = D.Stones[Index];
			const FVector Spot = Stone.Location + FRotator(0.f, Stone.Yaw + FCString::Atof(*Parts[2]), 0.f).Vector() * FCString::Atod(*Parts[1]) * 100.0;
			const double Off = FVector::Dist2D(Hero->GetActorLocation(), Spot);
			Is = FString::Printf(TEXT("he stands %.0f cm from that spot (%.0f %.0f), %.0f cm from %s's middle"), Off, Spot.X, Spot.Y,
				FVector::Dist2D(Hero->GetActorLocation(), Stone.Location), *Stone.Id.ToString());
			bPass = Off <= FCString::Atod(*Parts[3]);
		}
	}
	else if (Word == TEXT("onfloor"))
	{
		// The demon stands on the arena's floor (his feet within Value cm of it), not on something over it.
		const ACharacter* It = Demon->GetDemonBody();
		const float Gap = It ? static_cast<float>(It->GetActorLocation().Z - It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - UBSDemonSubsystem::GetData().Arena.Z) : 0.f;
		Is = It ? FString::Printf(TEXT("his feet %.0f cm over the arena's floor"), Gap) : FString(TEXT("no demon"));
		bPass = It && FMath::Abs(Gap) <= Number;
	}
	else if (Word == TEXT("arenaclear"))
	{
		// Nothing of the world stands over the arena's floor (a rock, the mountain's ground, a tree): Value is how many of
		// its points may (0 for none).
		int32 Points = 0;
		float Highest = 0.f;
		FString InTheWay;
		const int32 Over = Demon->ArenaInTheWay(Points, Highest, InTheWay);
		Is = Over < 0 ? FString(TEXT("the arena is not placed here"))
			: FString::Printf(TEXT("%d of %d points of the floor with something over it (the highest %.0f cm over the floor)%s%s"), Over, Points, Highest,
				InTheWay.IsEmpty() ? TEXT("") : TEXT(": "), *InTheWay);
		bPass = Over >= 0 && Over <= Number;
	}
	// ---- the measure (BSDemonMeasure 1 first; UBSDemonSubsystem::FMeasure)
	else if (Word == TEXT("kneel"))
	{
		// Seconds from this machine's loading screen gone to his first move.
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		const float Knelt = M.SeenAt >= 0.0 && M.FirstMoveAt >= 0.0 ? static_cast<float>(M.FirstMoveAt - M.SeenAt) : -1.f;
		InRange(TEXT("seconds he knelt, from the loading screen gone to his first move:"), Knelt);
		if (const float More = (2.f * DemonCheatsLagMs() + 2.f * DemonCheatsLostWordMs()) / 1000.f; !bPass && More > 0.f)
		{
			// (He rises when the server has this client's word that its screen is gone, and the client hears of it: two ways.)
			bPass = Knelt >= Min && Knelt <= Max + More;
			Is += FString::Printf(TEXT(" (this line is delayed on purpose: %.2f s at the most)"), Max + More);
		}
	}
	else if (Word == TEXT("heldstill"))
	{
		// From his rise to the end of his Awakening clip his body stays where he knelt (Value cm at most), and he takes no step in it.
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("his body went %.1f cm from where he knelt before his Awakening clip ended; his first step %s"), M.HeldMoveCm,
			M.FirstStepAt < 0.0 ? TEXT("not taken yet") : M.ClipLeftAtStep >= 0.f ? *FString::Printf(TEXT("with %.2f s of the clip left"), M.ClipLeftAtStep) : TEXT("after the clip"));
		bPass = M.RiseAt >= 0.0 && M.FightAt >= 0.0 && M.HeldMoveCm <= FCString::Atof(*Value) && M.ClipLeftAtStep < 0.f;
	}
	else if (Word == TEXT("ringlag"))
	{
		// Milliseconds from his right foot's contact to the first of the stomp's ring of fire.
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		const bool bSeen = M.ContactAt >= 0.0 && M.RingAt >= 0.0;
		const float Late = bSeen ? static_cast<float>((M.RingAt - M.ContactAt) * 1000.0) : -99999.f;
		InRange(TEXT("ms from his right foot's contact to the ring of fire:"), Late);
		Is += FString::Printf(TEXT(" (his toe %.1f cm over its rest when the ring began)"), M.ToeAtRingCm);
		if (const float More = DemonCheatsLostWordMs(); !bPass && bSeen && More > 0.f)
		{
			// (A joined client's ring waits for the server's word of the blow: 458 ms late on 13 Dec 2026, one word lost.)
			bPass = Late >= Min && Late <= Max + More;
			Is += FString::Printf(TEXT(" (this line loses packets on purpose: %.0f ms at the most)"), Max + More);
		}
	}
	else if (Word == TEXT("ringframes"))
	{
		// The ring of fire comes within Value frames of his right foot's contact, of the cracks and of the blow (0: all
		// on the same frame).
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		const int64 ToContact = static_cast<int64>(M.RingFrame) - static_cast<int64>(M.ContactFrame);
		const int64 ToCracks = static_cast<int64>(M.RingFrame) - static_cast<int64>(M.CrackFrame);
		const int64 ToBlow = static_cast<int64>(M.RingFrame) - static_cast<int64>(M.BlowFrame);
		Is = FString::Printf(TEXT("the ring of fire %lld frames after his right foot's contact, %lld after the cracks and %lld after the blow%s"), ToContact, ToCracks, ToBlow,
			M.BlowAt < 0.0 ? TEXT(" (no blow landed: nobody stood in it, or the rules run elsewhere)") : TEXT(""));
		bPass = M.RingAt >= 0.0 && M.CrackAt >= 0.0 && M.ContactAt >= 0.0 && FMath::Abs(ToContact) <= Number && FMath::Abs(ToCracks) <= Number && (M.BlowAt < 0.0 || FMath::Abs(ToBlow) <= Number);
	}
	else if (Word == TEXT("stomponce"))
	{
		// The newest stomp made one ring of fire, one set of cracks and one shake of the camera on this machine, and dealt
		// Value blows (one for each hero who stood in it; where the rules run elsewhere, 0).
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("stomp %d made %d rings of fire, %d sets of cracks and %d shakes of the camera, and dealt %d blows"), M.Stomps, M.StompRings, M.StompCracks, M.StompShakes, M.StompHits);
		bPass = M.Stomps > 0 && M.StompRings == 1 && M.StompCracks == 1 && M.StompShakes == 1 && M.StompHits == Number;
	}
	else if (Word == TEXT("stompmade"))
	{
		// All his stomps on this machine so far have made Value rings of fire and as many sets of cracks (a stomp broken
		// before its blow makes none).
		Is = FString::Printf(TEXT("his stomps have made %d rings of fire and %d sets of cracks on this machine"), Demon->CountStompRings(), Demon->CountStompCracks());
		bPass = Demon->CountStompRings() == Number && Demon->CountStompCracks() == Number;
	}
	else if (Word == TEXT("flames"))
	{
		// His death's flames burn on at least Value of his bones now.
		Is = FString::Printf(TEXT("%d of his death's flames burn on his body"), Demon->CountDeathFlames());
		bPass = Number > 0 ? Demon->CountDeathFlames() >= Number : Demon->CountDeathFlames() == 0;
	}
	else if (Word == TEXT("floor"))
	{
		// The arena's floor: Value of its pentagrams shown here: 7 before his fall (the big one, the five
		// in its spaces between the big star's points and the middle one, each with its own paint, glow, size and the big
		// one with its own picture); 0 once he has fallen and the floor has faded, with only the way back's own decal
		// shown in its middle (on the middle one, hidden under it). Either way all seven were made and are there.
		FString Found;
		int32 InSpaces = 0;
		bool bBig = false;
		bool bMiddle = false;
		bool bOwnLook = false;
		int32 Made = 0;
		bool bPortal = false;
		const int32 Shown = Demon->CountFloorPentagrams(InSpaces, bBig, bMiddle, bOwnLook, Made, bPortal, Found);
		Is = FString::Printf(TEXT("%d of the floor's pentagrams shown, of %d made (the big one %s, the middle one %s, the way back's own %s), %d of the five spaces between the big star's points hold a small one, each %s: %s"),
			Shown, Made, bBig ? TEXT("shown") : TEXT("NOT shown"), bMiddle ? TEXT("shown") : TEXT("not shown"), bPortal ? TEXT("shown in the middle") : TEXT("not shown"),
			InSpaces, bOwnLook ? TEXT("with its own glow and paint") : TEXT("NOT with its own glow and paint"), *Found);
		bPass = Made == 7 && Shown == Number
			&& (Number == 0 ? bPortal : !bPortal && InSpaces == 5 && bBig && bMiddle == (Number >= 7) && bOwnLook);
	}
	else if (Word == TEXT("floorfade"))
	{
		// The floor's fade at his death as this machine showed it (7 Dec 2026: the big one over 3 s from the start
		// of his death, the small ones 1 s later): Value is "the big one's start,its end,the small ones' start,their end"
		// in seconds into his death, each to 0.15 s; and no step: the largest change of either from one frame to the next
		// at most 0.05 of the whole (at 3 s for the whole, a frame of a tenth of a second changes it by 0.033). A frame
		// longer than that (a test's picture holds the game) is counted apart: the fade goes on by the clock meanwhile.
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		// Each of the six is read on its own: the five small ones' first and last start, and their first and last end,
		// are each held to the small ones' values. The steps (of any of the six) are measured only in frames of 0.1 s or
		// less: at least 10 of them, and the long frames may hold no more than 0.5 s of the fade's time unseen (else the
		// check cannot say there was no step, and fails).
		const UBSDemonSubsystem::FFloorFade& Fade = Demon->GetFloorFade();
		Is = FString::Printf(TEXT("the big pentagram faded from %.3f s to %.3f s into his death (%.3f s); the five small ones began from %.3f to %.3f s and were gone from %.3f to %.3f s (%d began, %d gone); the largest step of any of the six from one frame to the next %.4f, in %d frames of 0.1 s or less (%d longer, %.2f s of the fade in them)"),
			Fade.BigFrom, Fade.BigTo, Fade.BigTo - Fade.BigFrom, Fade.SmallFrom, Fade.SmallFromLast, Fade.SmallToFirst, Fade.SmallTo, Fade.SmallBegun,
			Fade.SmallGone, Fade.Step, Fade.ShortFrames, Fade.LongFrames, Fade.LongSeconds);
		const float Seen[] = {Fade.BigFrom, Fade.BigTo, Fade.SmallFrom, Fade.SmallTo, Fade.SmallFromLast, Fade.SmallToFirst};
		const int32 Due[] = {0, 1, 2, 3, 2, 3};   // (which of Value's four each is held to)
		bPass = Fade.IsSeen() && Fade.SmallBegun == 5 && Parts.Num() == 4 && Fade.Step <= 0.05f && Fade.ShortFrames >= 10 && Fade.LongSeconds <= 0.5f;
		for (int32 Index = 0; bPass && Index < 6; ++Index)
		{
			bPass = FMath::Abs(Seen[Index] - FCString::Atof(*Parts[Due[Index]])) <= 0.15f;
		}
	}
	else if (Word == TEXT("dyinglength"))
	{
		// Where the rules run: his last death lasted from Min to Max seconds by the phase's clock when the way back
		// opened (PortalAtSeconds, and the frame that crossed it).
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const float Length = Demon->GetDyingLength();
		Is = FString::Printf(TEXT("his last death lasted %.3f s when the way back opened"), Length);
		bPass = Parts.Num() == 2 && Length >= FCString::Atof(*Parts[0]) && Length <= FCString::Atof(*Parts[1]);
	}
	else if (Word == TEXT("strength"))
	{
		// His health and his blows as this machine has them (7 Dec 2026: half his strength and half his health). Value
		// is "health,chop's least,chop's most,stomp's least,stomp's most,fireball's least,fireball's most": the stomp and
		// the fireball are factors of the chop (BSCombatSettings), checked as the blows they make, to 0.05.
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const UBSCombatComponent* Unit = DemonCombat ? DemonCombat : UBSCombatSubsystem::GetCombatOf(Demon->GetDemonBody());
		const FBSCreatureSpec* Spec = Unit ? Unit->GetCreatureSpec() : nullptr;
		const UBSCombatSettings* Rules = UBSCombatSettings::Get();
		auto Factor = [Rules](const TCHAR* Id)
		{
			const FBSCreatureAbilityRow* Row = Rules ? Rules->CreatureAbilities.FindByPredicate([Id](const FBSCreatureAbilityRow& Each) { return Each.Id == FName(Id); }) : nullptr;
			return Row ? Row->DamageFactor : 0.f;
		};
		const float Health = Unit ? Unit->GetMaxHealth() : 0.f;
		const float Low = Spec ? Spec->Attack.DamageMin : 0.f;
		const float High = Spec ? Spec->Attack.DamageMax : 0.f;
		const float Stomp = Factor(TEXT("ab_demon_stomp"));
		const float Fireball = Factor(TEXT("ab_demon_fireball"));
		Is = FString::Printf(TEXT("his health %.0f, a chop %.0f to %.0f, the stomp %.2f to %.2f, the fireball %.2f to %.2f"), Health, Low, High,
			Low * Stomp, High * Stomp, Low * Fireball, High * Fireball);
		const float Wanted[] = {Health, Low, High, Low * Stomp, High * Stomp, Low * Fireball, High * Fireball};
		bPass = Spec && Parts.Num() == static_cast<int32>(UE_ARRAY_COUNT(Wanted));
		for (int32 Index = 0; bPass && Index < Parts.Num(); ++Index)
		{
			bPass = FMath::IsNearlyEqual(Wanted[Index], FCString::Atof(*Parts[Index]), Index < 3 ? 0.5f : 0.05f);
		}
	}
	else if (Word == TEXT("portalfires"))
	{
		// The beaten arena's small pentagram: no tall fire on its points and none in its middle. Value
		// is how many there may be (0).
		FString Found;
		const int32 Fires = Demon->CountPortalFires(Found);
		Is = FString::Printf(TEXT("%d fires on the beaten arena's pentagram; %s"), Fires, *Found);
		bPass = Fires >= 0 && Fires <= Number;
		Unseen();
	}
	else if (Word == TEXT("ringtoe"))
	{
		// His right toe is no higher than Value cm over the height it stands at on the frame the ring of fire begins.
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("his right toe %.1f cm over the height it stands at when the ring of fire began"), M.ToeAtRingCm);
		bPass = M.RingAt >= 0.0 && M.ToeAtRingCm >= -5.f && M.ToeAtRingCm <= FCString::Atof(*Value);
	}
	else if (Word == TEXT("ringoff"))
	{
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("the ring of fire's middle %.0f cm from the ground under his right foot"), M.RingOffCm);
		bPass = M.RingOffCm >= 0.f && M.RingOffCm <= FCString::Atof(*Value);
		Unseen();   // (with no effect made its place is the caster's)
	}
	else if (Word == TEXT("contactat"))
	{
		// (A blow lands on the first frame after its moment, and its clock began with the frame the wind-up began in: the
		// range allows for the length of those two frames, which on a busy machine is a tenth of a second.)
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		const bool bSeen = M.TellAt >= 0.0 && M.ContactAt >= 0.0;
		const float Took = bSeen ? static_cast<float>(M.ContactAt - M.TellAt) : -1.f;
		DemonCheatsRange(Value, Min, Max);
		Is = FString::Printf(TEXT("seconds from the stomp's wind-up to his right foot's contact: %.3f (the wind-up's first frame %.0f ms long, the contact's %.0f ms)"), Took, M.TellFrameSeconds * 1000.f, M.ContactFrameSeconds * 1000.f);
		bPass = bSeen && Took + M.TellFrameSeconds >= Min - 0.001f && Took - M.ContactFrameSeconds <= Max + 0.001f;
	}
	else if (Word == TEXT("stomplen"))
	{
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		InRange(TEXT("seconds from the stomp's wind-up until he is free again:"), M.TellAt >= 0.0 && M.FreeAt >= 0.0 ? static_cast<float>(M.FreeAt - M.TellAt) : -1.f);
	}
	else if (Word == TEXT("swordstill"))
	{
		// From the moment the thrown sword lies until it has faded: it went Value cm at most from where it lay.
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("the sword %s: %.2f cm at most from where it lay (the blade as drawn %.2f cm, its marks %.2f cm), %.2f cm in one frame at most, %.1f cm in all (inside his body's frame %.2f cm, his body's frame %.2f cm)"),
			M.bSwordDone ? TEXT("lay until it faded") : M.bSwordLies ? TEXT("still lies") : TEXT("was not thrown"), M.SwordMoveCm, M.SwordDrawnCm, M.SwordMarksCm, M.SwordStepCm, M.SwordPathCm, M.SwordInBodyCm, M.BodyFrameCm);
		bPass = M.bSwordDone && M.SwordMoveCm <= FCString::Atof(*Value);
	}
	else if (Word == TEXT("swordpath"))
	{
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("the lying sword went %.1f cm in all, frame by frame"), M.SwordPathCm);
		bPass = M.bSwordDone && M.SwordPathCm <= FCString::Atof(*Value);
	}
	else if (Word == TEXT("slide"))
	{
		// His feet in the walks measured: a foot that stands on the floor went Value cm at most over it, in the worst walk.
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("%d walks measured: the last %.0f cm with %.1f cm of slide, the worst slide %.1f cm (a standing foot held %.1f cm at most from its clip's place, let go %d times)"),
			M.Walks, M.WalkCm, M.SlideCm, M.WorstSlideCm, M.FeetHeldOffCm, M.FeetLetGo);
		bPass = M.Walks > 0 && M.WorstSlideCm <= FCString::Atof(*Value);
	}
	else if (Word == TEXT("drawn"))
	{
		// His body as drawn in the walks measured: "cm,deg" at most off the height and the turn it stood at under his
		// capsule before his first step (a joined client's engine moves the drawn body about its capsule as it glides).
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		FString Cm, Deg;
		Value.Split(TEXT(","), &Cm, &Deg);
		Is = FString::Printf(TEXT("%d walks measured: his body drawn %.1f cm at most off its height under his capsule and %.1f degrees off its turn"), M.Walks, M.DrawnOffCm, M.DrawnOffDeg);
		bPass = M.Walks > 0 && !Cm.IsEmpty() && !Deg.IsEmpty() && M.DrawnOffCm <= FCString::Atof(*Cm) && M.DrawnOffDeg <= FCString::Atof(*Deg);
	}
	else if (Word == TEXT("inclip"))
	{
		// How far his body went over the floor while a clip played on him whole (an attack, the stomp, the fireball, the Awakening).
		const UBSDemonSubsystem::FMeasure& M = Demon->GetMeasure();
		Is = FString::Printf(TEXT("his body went %.1f cm over the floor while a clip played on him"), M.InClipCm);
		bPass = M.InClipCm <= FCString::Atof(*Value);
	}
	else if (Word == TEXT("grass"))
	{
		Is = FString::Printf(TEXT("%d boxes keep the grass out of the pentagram's glade"), Demon->GetGrassBoxes());
		bPass = Demon->GetGrassBoxes() == Number;
	}
	else if (Word == TEXT("placed"))
	{
		Is = FString::Printf(TEXT("%d pieces placed"), Demon->CountPlaced());
		bPass = Demon->CountPlaced() >= Number;
	}
	else if (Word == TEXT("blade")) { Flag(TEXT("the blade's fire"), Demon->IsBladeBurning()); Unseen(); }
	else if (Word == TEXT("hand")) { Flag(TEXT("the fireball in his hand"), Demon->IsHandFireShown()); Unseen(); }
	else if (Word == TEXT("cracks"))
	{
		Is = FString::Printf(TEXT("%d cracks"), Demon->CountCracks());
		bPass = Demon->CountCracks() >= Number;
	}
	else if (Word == TEXT("crackglow")) { InRange(TEXT("the newest crack's glow"), Demon->GetNewestCrackGlow()); }
	else if (Word == TEXT("dissolve")) { InRange(TEXT("his body's dissolve"), Demon->GetBodyDissolve()); }
	else if (Word == TEXT("sword")) { InRange(TEXT("his sword's dissolve"), Demon->GetSwordDissolve()); }
	else if (Word == TEXT("body")) { Flag(TEXT("his body shown"), Demon->IsBodyShown()); }
	else if (Word == TEXT("portal")) { Flag(TEXT("the way back open"), Demon->IsPortalOpen()); }
	else if (Word == TEXT("kill"))
	{
		// A blow of the ability Value struck this hero down: exactly one record of it since the mark, on this hero, with
		// damage, that ended his life (the server's record of damage dealt, HandleDamage).
		const FName Skill(*Value);
		const UBSCombatComponent* Own = UBSCombatSubsystem::GetCombatOf(Hero);
		const FString Name = Own ? Own->GetUnitName() : FString();
		int32 Kills = 0;
		FString Falls;
		for (const UBSDemonSubsystem::FBlow& Blow : Demon->GetBlows())
		{
			if (Blow.bKilled)
			{
				Falls += FString::Printf(TEXT("%s%s on %s for %.0f"), Falls.IsEmpty() ? TEXT("") : TEXT("; "), *Blow.Skill.ToString(), *Blow.Target, Blow.Amount);
				Kills += (Blow.Skill == Skill && !Name.IsEmpty() && Blow.Target == Name && Blow.Amount > 0.f) ? 1 : 0;
			}
		}
		Is = FString::Printf(TEXT("%d blows of %s struck %s down since the mark (the falls: %s)"), Kills, *Skill.ToString(), *Name, Falls.IsEmpty() ? TEXT("none") : *Falls);
		bPass = Kills == 1;
	}
	else if (Word == TEXT("blow") || Word == TEXT("blows") || Word == TEXT("noblow") || Word == TEXT("reach"))
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const FName Skill = Parts.Num() > 0 ? FName(*Parts[0]) : NAME_None;
		int32 Count = 0;
		float Low = 1.e9f;
		float High = -1.f;
		float Far = 0.f;
		for (const UBSDemonSubsystem::FBlow& Blow : Demon->GetBlows())
		{
			if (Blow.Skill == Skill)
			{
				++Count;
				Low = FMath::Min(Low, Blow.Amount);
				High = FMath::Max(High, Blow.Amount);
				Far = FMath::Max(Far, Blow.Distance);
			}
		}
		Is = FString::Printf(TEXT("%d blows of %s since the mark, %.0f to %.0f, the furthest at %.0f cm"), Count, *Skill.ToString(), Count ? Low : 0.f, Count ? High : 0.f, Far);
		if (Word == TEXT("blow"))
		{
			Min = Parts.Num() > 1 ? FCString::Atof(*Parts[1]) : 0.f;
			Max = Parts.Num() > 2 ? FCString::Atof(*Parts[2]) : 1.e9f;
			bPass = Count > 0 && Low >= Min && High <= Max;
		}
		else if (Word == TEXT("blows"))
		{
			bPass = Count >= (Parts.Num() > 1 ? FCString::Atoi(*Parts[1]) : 1);
		}
		else if (Word == TEXT("noblow"))
		{
			bPass = Count == 0;
		}
		else
		{
			bPass = Count > 0 && Far <= (Parts.Num() > 1 ? FCString::Atof(*Parts[1]) : 0.f);
		}
	}
	else if (Word == TEXT("item"))
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const FName Item = Parts.Num() > 0 ? FName(*Parts[0]) : NAME_None;
		const UBSInventoryComponent* Bag = UBSItemSubsystem::GetInventoryOf(Hero);
		const int32 Have = Bag ? Bag->CountOf(Item) : -1;
		Is = FString::Printf(TEXT("%d of %s in his bag"), Have, *Item.ToString());
		bPass = Have == (Parts.Num() > 1 ? FCString::Atoi(*Parts[1]) : 1);
	}
	else if (Word == TEXT("where"))
	{
		const FBSDemonData& D = UBSDemonSubsystem::GetData();
		const bool bArena = Demon->IsInArena(Hero->GetActorLocation());
		const float FromPentagram = static_cast<float>(FVector::Dist2D(Hero->GetActorLocation(), D.Pentagram));
		Is = FString::Printf(TEXT("he stands %s, %.0f m from the pentagram"), bArena ? TEXT("in the arena") : TEXT("outside the arena"), FromPentagram / 100.f);
		bPass = Value.Equals(TEXT("arena"), ESearchCase::IgnoreCase) ? bArena : (!bArena && FromPentagram < 1500.f);
	}
	else if (Word == TEXT("wall") || Word == TEXT("wallback") || Word == TEXT("wallfeet") || Word == TEXT("wallcamera") || Word == TEXT("walldemon")
		|| Word == TEXT("wallothers") || Word == TEXT("wallnet") || Word == TEXT("wallpress") || Word == TEXT("camerafree") || Word == TEXT("wallair"))
	{
		// The wall's watch since BSDemonWall 1 (it runs on, or it was ended by BSDemonWall 0 and kept).
		const UBSDemonSubsystem::FWallWatch& W = Demon->GetWallWatch();
		const float Face = UBSDemonSubsystem::GetWallInnerCm();
		const int32 Net = Demon->CountWallNet() - W.NetAtStart;
		if (W.Frames <= 0)
		{
			Is = TEXT("the wall was not watched (BSDemonWall 1)");
		}
		else if (Word == TEXT("wall"))
		{
			// "min,max": how far short of the wall's face his capsule's edge came at its furthest, in cm (0 is a touch; under
			// 0 he was in it). And he was in the arena's space in every frame.
			DemonCheatsRange(Value, Min, Max);
			const float Short = Face - W.EdgeCm;
			Is = FString::Printf(TEXT("the hero's edge came within %.1f cm of the wall's face (%.0f cm from the middle), %d of %d frames outside the arena"), Short, Face, W.OutFrames, W.Frames);
			bPass = Short >= Min - 0.001f && Short <= Max + 0.001f && W.OutFrames == 0;
		}
		else if (Word == TEXT("wallpress"))
		{
			Is = FString::Printf(TEXT("%d frames pressed on the wall"), W.PressFrames);
			bPass = W.PressFrames >= Number;
		}
		else if (Word == TEXT("wallback"))
		{
			// At most so many cm back towards the middle from one pressed frame to the next: no rubber-banding.
			Is = FString::Printf(TEXT("the largest step back between %d frames pressed on the wall %.2f cm"), W.PressFrames, W.BackStepCm);
			bPass = W.PressFrames > 0 && W.BackStepCm <= FCString::Atof(*Value) + 0.001f;
		}
		else if (Word == TEXT("wallfeet"))
		{
			DemonCheatsRange(Value, Min, Max);
			Is = FString::Printf(TEXT("his feet %.1f to %.1f cm over the floor"), W.LowestCm, W.HighestCm);
			bPass = W.LowestCm >= Min - 0.001f && W.HighestCm <= Max + 0.001f;
		}
		else if (Word == TEXT("wallair"))
		{
			// "cm": his feet rose at least this far over the floor while the wall was watched: a jump was made (a leap or a
			// step begun in a jump is begun in the air, not on the ground after a jump that did not happen).
			Is = FString::Printf(TEXT("his feet at most %.1f cm over the floor"), W.HighestCm);
			bPass = W.HighestCm >= FCString::Atof(*Value) - 0.001f;
		}
		else if (Word == TEXT("wallcamera"))
		{
			// "min,max": the camera's distance from him stayed within these: the wall did not pull it in.
			DemonCheatsRange(Value, Min, Max);
			Is = FString::Printf(TEXT("the camera %.0f to %.0f cm from him"), W.CameraNearCm, W.CameraFarCm);
			bPass = W.CameraFarCm > 0.f && W.CameraNearCm >= Min - 0.001f && W.CameraFarCm <= Max + 0.001f;
		}
		else if (Word == TEXT("camerafree"))
		{
			// "cm": the hero's camera never came nearer the demon's body than this, and never into him.
			Is = FString::Printf(TEXT("the camera no nearer the demon's body than %.0f cm, inside him in %d of %d frames"), W.CameraDemonCm, W.CameraInDemonFrames, W.CameraDemonFrames);
			bPass = W.CameraDemonFrames > 0 && W.CameraInDemonFrames == 0 && W.CameraDemonCm >= FCString::Atof(*Value) - 0.001f;
		}
		else if (Word == TEXT("walldemon") || Word == TEXT("wallothers"))
		{
			DemonCheatsRange(Value, Min, Max);
			const float Edge = Word == TEXT("walldemon") ? W.DemonEdgeCm : W.OthersEdgeCm;
			const float Short = Face - Edge;
			Is = FString::Printf(TEXT("%s edge came within %.1f cm of the wall's face (at most %.1f cm from the middle)"), Word == TEXT("walldemon") ? TEXT("the demon's") : TEXT("another hero's"), Short, Edge);
			bPass = Edge > 0.f && Short >= Min - 0.001f && Short <= Max + 0.001f;
		}
		else
		{
			Is = FString::Printf(TEXT("the net under the wall caught %d since the watch began"), Net);
			bPass = Net == Number;
		}
	}
	else if (Word == TEXT("size"))
	{
		// "scale,capsule radius,capsule half height": the demon's body as it stands, each to 0.5 (cm) or 0.005 (scale).
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		const ACharacter* It = Demon->GetDemonBody();
		const UCapsuleComponent* Capsule = It ? It->GetCapsuleComponent() : nullptr;
		const float Scale = It && It->GetMesh() ? static_cast<float>(It->GetMesh()->GetComponentScale().Z) : 0.f;
		const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : 0.f;
		const float Half = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.f;
		Is = FString::Printf(TEXT("his mesh's scale %.3f, his capsule's radius %.1f and half height %.1f cm"), Scale, Radius, Half);
		bPass = Capsule && Parts.Num() == 3 && FMath::Abs(Scale - FCString::Atof(*Parts[0])) <= 0.005f && FMath::Abs(Radius - FCString::Atof(*Parts[1])) <= 0.5f
			&& FMath::Abs(Half - FCString::Atof(*Parts[2])) <= 0.5f;
	}
	else
	{
		Is = TEXT("no such check");
	}
	if (bNotAsked)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSDemonExpect %s %s: NOT ASKED, nothing is drawn in this run"), *What, *Value);
		return;
	}
	Verdict(FString::Printf(TEXT("BSDemonExpect %s %s: %s"), *What, *Value, *Is), bPass);
}
