#include "BSTravelCheats.h"
#include "BSTravelSubsystem.h"
#include "BSHeroPawn.h"
#include "BSLoadingSubsystem.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSPlayerKeys.h"
#include "BSUIMapSigns.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"
#include "Misc/App.h"

namespace
{
	const FName TravelCheatsService(TEXT("travel"));

	FVector TravelCheatsFeet(const APawn* Hero)
	{
		const ACharacter* Body = IBSHeroPawn::CharacterOf(Hero);
		const float Half = Body && Body->GetCapsuleComponent() ? Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		return Hero->GetActorLocation() - FVector(0.0, 0.0, Half);
	}

	float TravelCheatsYawOff(float A, float B)
	{
		return FMath::Abs(FRotator::NormalizeAxis(A - B));
	}
}

void UBSTravelCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSTravelCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSTravelCheats>(Manager));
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

APawn* UBSTravelCheats::GetHero() const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!IBSHeroPawn::CharacterOf(Hero))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTravel: the player has no hero"));
		return nullptr;
	}
	return Hero;
}

UBSTravelSubsystem* UBSTravelCheats::GetTravel() const
{
	UBSTravelSubsystem* Travel = UBSTravelSubsystem::Get(GetPlayerController());
	if (!Travel)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTravel: no fast travel in this world"));
	}
	return Travel;
}

void UBSTravelCheats::Verdict(const FString& Line, bool bPass) const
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

void UBSTravelCheats::BSTravelList()
{
	const UBSTravelSubsystem* Travel = GetTravel();
	if (!Travel)
	{
		return;
	}
	const APawn* Hero = GetPlayerController() ? GetPlayerController()->GetPawn() : nullptr;
	for (const FBSTravelDestination& Each : UBSTravelSubsystem::GetData().Destinations)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTravelList %s (%s): sign at %.0f %.0f %.0f yaw %.0f; arrive at %.0f %.0f %.0f facing %.0f; in the level %d, open %d, unlocked %d, %.0f m away: %s"),
			*Each.Id.ToString(), *Each.Name, Each.Sign.X, Each.Sign.Y, Each.Sign.Z, Each.SignYaw, Each.Arrive.X, Each.Arrive.Y, Each.Arrive.Z, Each.ArriveYaw, Travel->IsSignHere(Each.Id) ? 1 : 0,
			Each.bOpen ? 1 : 0, Travel->IsUnlocked(Hero, Each.Id) ? 1 : 0, Hero ? FVector::Dist2D(Hero->GetActorLocation(), Each.Sign) / 100.0 : -1.0, *Each.What);
	}
}

void UBSTravelCheats::BSTravelGo(FName DestinationId, float Metres, float Turn)
{
	const FBSTravelDestination* Sign = UBSTravelSubsystem::GetData().Find(DestinationId);
	APawn* Hero = GetHero();
	ACharacter* Body = IBSHeroPawn::CharacterOf(Hero);
	if (!Sign || !Body)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTravelGo %s: no such destination, or no hero: FAIL"), *DestinationId.ToString());
		return;
	}
	// The board hangs on the post's +Y side (its arm points at the way): he stands out there, facing the post.
	const FVector Out = FRotator(0.f, Sign->SignYaw + Turn, 0.f).RotateVector(FVector(0.0, 1.0, 0.0));
	FVector Feet = Sign->Sign + Out * (Metres * 100.f);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Out.Y, -Out.X));
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		// The server places a joined client's hero (stage 1's rule).
		GetPlayerController()->ConsoleCommand(FString::Printf(TEXT("BSNetPlace %.0f %.0f ground %.0f"), Feet.X, Feet.Y, Yaw));
		UE_LOG(LogBrokenSky, Display, TEXT("BSTravelGo %s: the server is asked to put him %.1f m from its post"), *DestinationId.ToString(), Metres);
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("BSTravelGo"), false, Hero);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.0, 0.0, 1500.0), Feet - FVector(0.0, 0.0, 1500.0), ECC_Visibility, Params))
	{
		Feet.Z = Hit.ImpactPoint.Z;
	}
	const float Half = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Body->SetActorLocation(Feet + FVector(0.0, 0.0, Half + 4.0), false, nullptr, ETeleportType::TeleportPhysics);
	if (IBSHeroPawn* Facing = Cast<IBSHeroPawn>(Body))
	{
		Facing->SetFacingYaw(Yaw);
	}
	Body->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.f));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSTravelGo %s: he stands %.1f m from its post at %.0f %.0f %.0f, facing it"), *DestinationId.ToString(), Metres, Feet.X, Feet.Y, Feet.Z);
}

void UBSTravelCheats::BSTravelOpen()
{
	UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	UBSUISubsystem* UI = UBSUISubsystem::Get(GetPlayerController());
	const FBSTravelDestination* At = Hero ? Travel->SignInReach(Hero) : nullptr;
	if (!UI || !At)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTravelOpen: no sign in his reach, or no interface: FAIL"));
		return;
	}
	UI->OpenTravelMap(At->Id);
	UE_LOG(LogBrokenSky, Display, TEXT("BSTravelOpen: the map of the sign of %s is open %d"), *At->Id.ToString(), UI->GetModel().TravelSign == At->Id ? 1 : 0);
}

void UBSTravelCheats::BSTravelTo(FName DestinationId)
{
	UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	UBSUISubsystem* UI = UBSUISubsystem::Get(GetPlayerController());
	if (!Hero)
	{
		return;
	}
	if (UI && !UI->GetModel().TravelSign.IsNone())
	{
		// A click at its mark's place on the picture, taken as the map's own click takes it: the mark found there by
		// FindMapMarkAt (other marks may lie near), then ClickMap.
		const TArray<FBSUIMapMark>& Marks = UI->GetModel().Marks;
		const int32 Own = Marks.IndexOfByPredicate([DestinationId](const FBSUIMapMark& Mark) { return Mark.Service == TravelCheatsService && Mark.Key == DestinationId; });
		if (Own == INDEX_NONE)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTravelTo %s: no mark of it on the map of the sign: FAIL"), *DestinationId.ToString());
			return;
		}
		const FVector2f At = UI->GetMapView().ToShown(UI->WorldToMapUV(Marks[Own].World, false)) * UI->GetMapPictureSize();
		const int32 Index = UI->FindMapMarkAt(At, FBSUIMapSigns::MapReach);
		if (Index != Own)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTravelTo %s: a click on its mark at %.0f, %.0f takes %s instead: FAIL"), *DestinationId.ToString(), At.X, At.Y,
				Marks.IsValidIndex(Index) ? *Marks[Index].Key.ToString() : TEXT("nothing"));
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSTravelTo %s: a click at its mark (%.0f, %.0f) on the map of the sign of %s"), *DestinationId.ToString(), At.X, At.Y,
			*UI->GetModel().TravelSign.ToString());
		UI->ClickMap(Index);
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSTravelTo %s: asked as the map's click would (no map of a sign is open)"), *DestinationId.ToString());
	Travel->Travel(Hero, DestinationId);
}

void UBSTravelCheats::BSTravelForceCover(int32 On)
{
	if (UBSTravelSubsystem* Travel = GetTravel())
	{
		Travel->SetForceCover(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSTravelForceCover %d: a trip brings the loading screen %s"), On, On != 0 ? TEXT("always") : TEXT("when the run has it"));
	}
}

void UBSTravelCheats::BSTravelAsk(FName DestinationId)
{
	UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	if (Hero)
	{
		Travel->AskServer(Hero, DestinationId);
	}
}

void UBSTravelCheats::BSTravelUnlock(FName DestinationId)
{
	UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	if (!Hero)
	{
		return;
	}
	for (const FBSTravelDestination& Each : UBSTravelSubsystem::GetData().Destinations)
	{
		if (DestinationId == TEXT("all") || Each.Id == DestinationId)
		{
			Travel->Unlock(Hero, Each.Id, TEXT("a test's command"));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSTravelUnlock %s: %s"), *DestinationId.ToString(), *Travel->Describe(Hero));
}

void UBSTravelCheats::BSTravelLock()
{
	UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	if (Hero)
	{
		Travel->LockAll(Hero);
		UE_LOG(LogBrokenSky, Display, TEXT("BSTravelLock: %s"), *Travel->Describe(Hero));
	}
}

void UBSTravelCheats::BSTravelStatus()
{
	const UBSTravelSubsystem* Travel = GetTravel();
	const APawn* Hero = Travel ? GetHero() : nullptr;
	if (Hero)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTravelStatus: %s; %d of %d signs in the level, %d painted"), *Travel->Describe(Hero), Travel->CountSignsInLevel(),
			UBSTravelSubsystem::GetData().Destinations.Num(), Travel->CountNamesPainted());
	}
}

void UBSTravelCheats::BSTravelWait(int32 Arrivals, float Most)
{
	const UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Hero || !Keys)
	{
		Verdict(FString::Printf(TEXT("BSTravelWait %d: no hero or no script here"), Arrivals), false);
		return;
	}
	const TWeakObjectPtr<APawn> WeakHero(Hero);
	const TWeakObjectPtr<const UBSLoadingSubsystem> Loading(UBSLoadingSubsystem::Get(Hero));
	// The hero gone (his pawn taken away): the wait ends, and says FAIL.
	auto Arrived = [WeakHero, Loading, Arrivals]()
	{
		const UBSTravelComponent* Part = UBSTravelSubsystem::FindComponent(WeakHero.Get());
		if (!WeakHero.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTravelWait %d: the hero is gone: FAIL"), Arrivals);
			return true;
		}
		return Part && Part->Arrivals >= Arrivals && !Part->bTravelling && !(Loading.IsValid() && Loading->IsUp());
	};
	const FString What = FString::Printf(TEXT("%d arrivals, no trip under way and no loading screen"), Arrivals);
	Keys->HoldTestUntil(Arrived, 0.01f, FMath::Max(Most, 1.f), What,
		[What, Most, WeakHero]()
		{
			const UBSTravelComponent* Part = UBSTravelSubsystem::FindComponent(WeakHero.Get());
			UE_LOG(LogBrokenSky, Error, TEXT("BSTravelWait: %s: not within %.0f s (%d arrivals, travelling %d; the script went on): FAIL"), *What, Most, Part ? Part->Arrivals : -1,
				Part && Part->bTravelling ? 1 : 0);
		});
	const UBSTravelComponent* Part = UBSTravelSubsystem::FindComponent(Hero);
	UE_LOG(LogBrokenSky, Display, TEXT("BSTravelWait %d: %d arrivals now"), Arrivals, Part ? Part->Arrivals : 0);
}

void UBSTravelCheats::BSTravelWaitFlashes(int32 Count, float Most)
{
	const UBSTravelSubsystem* Travel = GetTravel();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Travel || !Keys)
	{
		Verdict(FString::Printf(TEXT("BSTravelWaitFlashes %d: no fast travel or no script here"), Count), false);
		return;
	}
	const TWeakObjectPtr<const UBSTravelSubsystem> Weak(Travel);
	const FString What = FString::Printf(TEXT("%d trips shown here"), Count);
	Keys->HoldTestUntil([Weak, Count]() { return !Weak.IsValid() || Weak->CountFlashesShown() >= Count; }, 0.01f, FMath::Max(Most, 1.f), What,
		[What, Most, Weak]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTravelWaitFlashes: %s: not within %.0f s (%d shown; the script went on): FAIL"), *What, Most, Weak.IsValid() ? Weak->CountFlashesShown() : -1);
		});
	UE_LOG(LogBrokenSky, Display, TEXT("BSTravelWaitFlashes %d: %d shown now"), Count, Travel->CountFlashesShown());
}

void UBSTravelCheats::BSTravelExpect(const FString& What, const FString& Value)
{
	UBSTravelSubsystem* Travel = GetTravel();
	APawn* Hero = Travel ? GetHero() : nullptr;
	const FString Head = FString::Printf(TEXT("BSTravelExpect %s %s"), *What, *Value);
	if (!Hero)
	{
		Verdict(Head + TEXT(" (no hero)"), false);
		return;
	}
	const UBSTravelComponent* Part = UBSTravelSubsystem::FindComponent(Hero);
	const UBSUISubsystem* UI = UBSUISubsystem::Get(GetPlayerController());
	const FBSTravelData& Data = UBSTravelSubsystem::GetData();
	FString First;
	FString Second;
	if (!Value.Split(TEXT(","), &First, &Second))
	{
		First = Value;
	}
	const int32 Number = FCString::Atoi(*Value);
	FString Is;
	bool bPass = false;
	if (What == TEXT("at"))
	{
		const FBSTravelDestination* Destination = Data.Find(FName(*Value));
		const FVector Feet = TravelCheatsFeet(Hero);
		if (Destination)
		{
			const double Across = FVector::Dist2D(Feet, Destination->Arrive);
			const double Up = Feet.Z - Destination->Arrive.Z;
			Is = FString::Printf(TEXT("his feet at %.0f %.0f %.0f: %.0f cm across and %.0f cm up from its arrival"), Feet.X, Feet.Y, Feet.Z, Across, Up);
			bPass = Across <= 200.0 && FMath::Abs(Up) <= 150.0;
		}
		else
		{
			Is = TEXT("no such destination");
		}
	}
	else if (What == TEXT("facing"))
	{
		const FBSTravelDestination* Destination = Data.Find(FName(*Value));
		const float Body = Hero->GetActorRotation().Yaw;
		const float Camera = Hero->GetController() ? Hero->GetController()->GetControlRotation().Yaw : Body;
		if (Destination)
		{
			Is = FString::Printf(TEXT("his body faces %.1f, the camera %.1f; the arrival %.1f"), FRotator::NormalizeAxis(Body), FRotator::NormalizeAxis(Camera), FRotator::NormalizeAxis(Destination->ArriveYaw));
			bPass = TravelCheatsYawOff(Body, Destination->ArriveYaw) <= 10.f && TravelCheatsYawOff(Camera, Destination->ArriveYaw) <= 10.f;
		}
		else
		{
			Is = TEXT("no such destination");
		}
	}
	else if (What == TEXT("refused"))
	{
		Is = Part ? FString::Printf(TEXT("%s (%d refusals)"), UBSTravelSubsystem::RefusalWord(Part->LastRefusal), Part->RefusalSerial) : TEXT("no part");
		bPass = Part && First == UBSTravelSubsystem::RefusalWord(Part->LastRefusal) && (Second.IsEmpty() || Part->RefusalSerial == FCString::Atoi(*Second));
	}
	else if (What == TEXT("arrivals"))
	{
		Is = Part ? FString::Printf(TEXT("%d arrivals"), Part->Arrivals) : TEXT("no part");
		bPass = (Part ? Part->Arrivals : 0) == Number;
	}
	else if (What == TEXT("last"))
	{
		Is = Part ? FString::Printf(TEXT("from %s to %s"), *Part->LastFrom.ToString(), *Part->LastTo.ToString()) : TEXT("no part");
		bPass = Part && (First.IsEmpty() || Part->LastFrom == FName(*First)) && Part->LastTo == FName(*Second);
	}
	else if (What == TEXT("unlocked"))
	{
		int32 Count = 0;
		for (const FBSTravelDestination& Each : Data.Destinations)
		{
			Count += Travel->IsUnlocked(Hero, Each.Id) ? 1 : 0;
		}
		Is = FString::Printf(TEXT("%d of %d open to him"), Count, Data.Destinations.Num());
		bPass = Count == Number;
	}
	else if (What == TEXT("has") || What == TEXT("lacks"))
	{
		Is = Travel->Describe(Hero);
		bPass = Travel->IsUnlocked(Hero, FName(*Value)) == (What == TEXT("has"));
	}
	else if (What == TEXT("map") && UI)
	{
		Is = FString::Printf(TEXT("the map is open %d, at the sign of %s"), UI->GetModel().bMapOpen ? 1 : 0, *UI->GetModel().TravelSign.ToString());
		bPass = (UI->GetModel().bMapOpen && !UI->GetModel().TravelSign.IsNone()) == (Number != 0);
	}
	else if (What == TEXT("prompt") && UI)
	{
		Is = FString::Printf(TEXT("the prompt is \"%s\""), *UI->GetModel().PromptText);
		bPass = (UI->GetModel().PromptText == TEXT("Fast travel")) == (Number != 0);
	}
	else if ((What == TEXT("marks") || What == TEXT("dim")) && UI)
	{
		int32 Count = 0;
		int32 Faded = 0;
		for (const FBSUIMapMark& Mark : UI->GetModel().Marks)
		{
			Count += Mark.Service == TravelCheatsService ? 1 : 0;
			Faded += Mark.Service == TravelCheatsService && Mark.bDim ? 1 : 0;
		}
		Is = FString::Printf(TEXT("%d signs on the map, %d of them faded"), Count, Faded);
		bPass = (What == TEXT("marks") ? Count : Faded) == Number;
	}
	else if (What == TEXT("inlevel"))
	{
		const int32 Count = Travel->CountSignsInLevel();
		Is = FString::Printf(TEXT("%d of %d signs in the level"), Count, Data.Destinations.Num());
		bPass = Count == Number;
	}
	else if (What == TEXT("painted"))
	{
		// Painted, and the pictures read back hold letters (not a blank picture).
		const int32 Painted = Travel->CountNamesPainted();
		const int32 Inked = Travel->CountNamesInked();
		// (A run that draws nothing, -NullRHI, has no pictures to read: there it is the painting alone.)
		const bool bDraws = FApp::CanEverRender();
		Is = FString::Printf(TEXT("%d boards painted, %d of their pictures with letters%s"), Painted, Inked, bDraws ? TEXT("") : TEXT(" (nothing is drawn in this run: not asked)"));
		bPass = Painted == Number && (Inked == Number || !bDraws);
	}
	else if (What == TEXT("words"))
	{
		const FString Words = Travel->PaintedWords(FName(*First));
		Is = FString::Printf(TEXT("the board of %s reads \"%s\""), *First, *Words);
		bPass = Words.Equals(Second, ESearchCase::IgnoreCase) && Travel->NamePicture(FName(*First)) != nullptr;
	}
	else if (What == TEXT("mounted"))
	{
		const ACharacter* Body = IBSHeroPawn::CharacterOf(Hero);
		const UBSMountComponent* Mount = Body ? Body->FindComponentByClass<UBSMountComponent>() : nullptr;
		const bool bOn = Mount && Mount->HasMount();
		Is = bOn ? TEXT("on a mount") : TEXT("on foot");
		bPass = bOn == (Number != 0);
	}
	else if (What == TEXT("gotoff"))
	{
		Is = Part ? FString::Printf(TEXT("got off on the last trip %d"), Part->bLastGotOff ? 1 : 0) : TEXT("no part");
		bPass = Part && Part->bLastGotOff == (Number != 0);
	}
	else if (What == TEXT("travelling"))
	{
		Is = Part ? FString::Printf(TEXT("travelling %d (to %s)"), Part->bTravelling ? 1 : 0, *Part->Going.ToString()) : TEXT("no part");
		bPass = (Part && Part->bTravelling) == (Number != 0);
	}
	else if (What == TEXT("flashat"))
	{
		// The last trip shown here arrived at this destination's arrival point (within 3 m), and its effect there played.
		const FBSTravelDestination* Destination = Data.Find(FName(*Value));
		const float Off = Destination ? static_cast<float>(FVector::Dist2D(Travel->LastFlashTo, Destination->Arrive)) : -1.f;
		Is = FString::Printf(TEXT("%d trips shown; the last arrived at x=%.0f y=%.0f, %.0f cm from the arrival point, its effect %s; vanished at x=%.0f y=%.0f, effect %s"),
			Travel->CountFlashesShown(), Travel->LastFlashTo.X, Travel->LastFlashTo.Y, Off, Travel->bLastFlashAppeared ? TEXT("played") : TEXT("not played"),
			Travel->LastFlashFrom.X, Travel->LastFlashFrom.Y, Travel->bLastFlashVanished ? TEXT("played") : TEXT("not played (far from this camera)"));
		bPass = Destination && Travel->CountFlashesShown() > 0 && Travel->bLastFlashAppeared && Off >= 0.f && Off <= 300.f;
	}
	else if (What == TEXT("loading"))
	{
		const UBSLoadingSubsystem* Loading = UBSLoadingSubsystem::Get(Hero);
		const bool bUp = Loading && Loading->IsUp();
		Is = bUp ? TEXT("the loading screen is up") : TEXT("no loading screen");
		bPass = bUp == (Number != 0);
	}
	else if (What == TEXT("flashes"))
	{
		Is = FString::Printf(TEXT("%d trips shown on this machine"), Travel->CountFlashesShown());
		bPass = Travel->CountFlashesShown() == Number;
	}
	else
	{
		Is = TEXT("an unknown check");
	}
	Verdict(FString::Printf(TEXT("%s: %s"), *Head, *Is), bPass);
}
