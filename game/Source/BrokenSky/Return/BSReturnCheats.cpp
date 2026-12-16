#include "BSReturnCheats.h"
#include "BSReturnComponent.h"
#include "BSReturnSettings.h"
#include "BSReturnSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSSaveSubsystem.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

void UBSReturnCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSReturnCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSReturnCheats>(Manager));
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

APawn* UBSReturnCheats::GetHero() const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!IBSHeroPawn::CharacterOf(Hero))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSReturn: the player has no hero"));
		return nullptr;
	}
	return Hero;
}

UBSReturnSubsystem* UBSReturnCheats::GetReturn() const
{
	UBSReturnSubsystem* Return = UBSReturnSubsystem::Get(GetPlayerController());
	if (!Return)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSReturn: no way back on this level"));
	}
	return Return;
}

void UBSReturnCheats::Verdict(const FString& Line, bool bPass) const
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

void UBSReturnCheats::BSReturn()
{
	UBSReturnSubsystem* Return = GetReturn();
	if (APawn* Hero = Return ? GetHero() : nullptr)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturn: asked (%s)"), *Return->Describe(Hero));
		Return->AskReturn(Hero);
	}
}

void UBSReturnCheats::BSReturnCancel()
{
	UBSReturnSubsystem* Return = GetReturn();
	if (APawn* Hero = Return ? GetHero() : nullptr)
	{
		Return->CancelReturn(Hero);
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturnCancel: asked"));
	}
}

void UBSReturnCheats::BSReturnStatus()
{
	UBSReturnSubsystem* Return = GetReturn();
	if (APawn* Hero = Return ? GetHero() : nullptr)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturnStatus: %s"), *Return->Describe(Hero));
	}
}

void UBSReturnCheats::BSReturnExpect(const FString& What, const FString& Value)
{
	UBSReturnSubsystem* Return = GetReturn();
	APawn* Hero = Return ? GetHero() : nullptr;
	const FString Head = FString::Printf(TEXT("BSReturnExpect %s %s"), *What, *Value);
	if (!Hero)
	{
		Verdict(Head + TEXT(" (no hero)"), false);
		return;
	}
	float Left = 0.f;
	EBSReturnStuck Stuck = EBSReturnStuck::None;
	const EBSReturnRefusal Refusal = Return->Evaluate(Hero, &Left, &Stuck);
	const UBSReturnComponent* Part = UBSReturnSubsystem::FindComponent(Hero);
	const ACharacter* Character = IBSHeroPawn::CharacterOf(Hero);
	FString Left2;
	FString Right2;
	if (!Value.Split(TEXT(","), &Left2, &Right2))
	{
		Left2 = Value;
	}
	FString Is;
	bool bPass = false;
	if (What == TEXT("refused"))
	{
		Is = FString::Printf(TEXT("%s (cooldown left %.0f s, stuck %s)"), UBSReturnSubsystem::RefusalWord(Refusal), Left, UBSReturnSubsystem::StuckWord(Stuck));
		bPass = Value == UBSReturnSubsystem::RefusalWord(Refusal);
	}
	else if (What == TEXT("refused_last"))
	{
		Is = Part ? UBSReturnSubsystem::RefusalWord(Part->LastRefusal) : TEXT("none");
		bPass = Value == Is;
	}
	else if (What == TEXT("stuck"))
	{
		Is = UBSReturnSubsystem::StuckWord(Stuck);
		bPass = Value == Is;
	}
	else if (What == TEXT("waiting"))
	{
		const bool bWaiting = Part && Part->bWaiting;
		Is = bWaiting ? TEXT("1") : TEXT("0");
		bPass = Value == Is;
	}
	else if (What == TEXT("ended"))
	{
		Is = Part ? UBSReturnSubsystem::EndWord(Part->LastEnd) : TEXT("none");
		bPass = Value == Is;
	}
	else if (What == TEXT("village"))
	{
		FName Place;
		FVector Middle;
		float Yaw = 0.f;
		bPass = Return->ChooseVillage(Character, Character->GetActorLocation(), Place, Middle, Yaw) && Place == FName(*Value);
		Is = Place.IsNone() ? TEXT("none") : Place.ToString();
	}
	else if (What == TEXT("in_trap"))
	{
		// The trap his feet are in (none), or "any".
		const FVector Feet = Character->GetActorLocation() - FVector(0.0, 0.0, Character->GetSimpleCollisionHalfHeight());
		const FBSReturnTrap* Trap = Return->FindTrap(Feet);
		Is = Trap ? Trap->Id.ToString() : TEXT("none");
		bPass = Value == TEXT("any") ? Trap != nullptr : Value == Is;
		Is += FString::Printf(TEXT(" (feet at x=%.0f y=%.0f z=%.0f)"), Feet.X, Feet.Y, Feet.Z);
	}
	else if (What == TEXT("trap_watch"))
	{
		const bool bWatch = Part && Part->bTrapWatch;
		Is = bWatch ? TEXT("1") : TEXT("0");
		bPass = Value == Is;
	}
	else if (What == TEXT("far"))
	{
		// Not at this safe place: farther than the metres given from its point.
		FVector Point;
		FString Name;
		const float Metres = Right2.IsEmpty() ? 200.f : FCString::Atof(*Right2);
		if (Return->PlacePoint(FName(*Left2), Point, &Name))
		{
			const float Away = static_cast<float>(FVector::Dist2D(Point, Character->GetActorLocation())) / 100.f;
			const FVector At = Character->GetActorLocation();
			Is = FString::Printf(TEXT("%.1f m from %s's point, at x=%.0f y=%.0f z=%.0f"), Away, *Name, At.X, At.Y, At.Z);
			bPass = Away > Metres;
		}
		else
		{
			Is = TEXT("no such safe place");
		}
	}
	else if (What == TEXT("near"))
	{
		FVector Point;
		FString Name;
		const float Metres = Right2.IsEmpty() ? 50.f : FCString::Atof(*Right2);
		if (Return->PlacePoint(FName(*Left2), Point, &Name))
		{
			const float Away = static_cast<float>(FVector::Dist2D(Point, Character->GetActorLocation())) / 100.f;
			const FVector At = Character->GetActorLocation();
			Is = FString::Printf(TEXT("%.1f m from %s's point, at x=%.0f y=%.0f z=%.0f"), Away, *Name, At.X, At.Y, At.Z);
			bPass = Away <= Metres;
		}
		else
		{
			Is = TEXT("no such safe place");
		}
	}
	else if (What == TEXT("mounted"))
	{
		const UBSMountComponent* Mount = Hero->FindComponentByClass<UBSMountComponent>();
		const bool bOn = Mount && Mount->HasMount();
		Is = bOn ? TEXT("1") : TEXT("0");
		bPass = Value == Is;
	}
	else if (What == TEXT("bar") || What == TEXT("menu"))
	{
		const UBSUISubsystem* Interface = UBSUISubsystem::Get(Hero);
		bool bOn = false;
		if (Interface)
		{
			const FBSUIModel& Model = Interface->GetModel();
			bOn = What == TEXT("menu") ? Model.bMenuOpen
				: (Model.Cast.EndKind == 0 && Model.Cast.Name == FString(BSLOC("Returning to the village")));
			Is = What == TEXT("menu") ? FString(bOn ? TEXT("1") : TEXT("0"))
				: FString::Printf(TEXT("%d (the bar: '%s', %s)"), bOn ? 1 : 0, *Model.Cast.Name, Model.Cast.EndKind == 0 ? TEXT("running") : Model.Cast.EndKind == 1 ? TEXT("finished") : TEXT("interrupted"));
		}
		bPass = Value == (bOn ? TEXT("1") : TEXT("0"));
	}
	else if (What == TEXT("reason"))
	{
		// The English source of the line (a pattern's, filled): the row draws it in the player's language.
		Is = UBSReturnSubsystem::ReasonText(Refusal, Left);
		const FString Wanted = Value == TEXT("none") ? FString() : Value.Replace(TEXT("_"), TEXT(" "));
		bPass = Is == Wanted;
		Is = Is.IsEmpty() ? TEXT("none") : Is;
	}
	else if (What == TEXT("row_enabled"))
	{
		Is = Refusal == EBSReturnRefusal::None ? TEXT("1") : TEXT("0");
		bPass = Value == Is;
	}
	else if (What == TEXT("found"))
	{
		const bool bFound = FName(*Left2) == UBSReturnSettings::Get()->DefaultPlace || (Part && Part->Found.Contains(FName(*Left2)));
		Is = bFound ? TEXT("1") : TEXT("0");
		bPass = Right2 == Is;
	}
	else if (What == TEXT("rescued"))
	{
		const int32 Rescues = Part ? Part->Rescues : 0;
		Is = FString::FromInt(Rescues);
		bPass = Rescues >= FCString::Atoi(*Value);
	}
	else
	{
		Verdict(Head + TEXT(" (no such check)"), false);
		return;
	}
	Verdict(FString::Printf(TEXT("%s: it is %s"), *Head, *Is), bPass);
}

void UBSReturnCheats::BSReturnFound(const FString& What, FName PlaceId)
{
	UBSReturnSubsystem* Return = GetReturn();
	UBSReturnComponent* Part = Return ? Return->ComponentOf(GetHero(), true) : nullptr;
	if (!Part)
	{
		return;
	}
	if (What == TEXT("reset"))
	{
		Part->Found.Reset();
	}
	else if (What == TEXT("add") && !PlaceId.IsNone())
	{
		Part->Found.Add(PlaceId);
	}
	else if (What == TEXT("all"))
	{
		if (const TArray<FBSSafePlace>* Places = Return->GetPlaces())
		{
			for (const FBSSafePlace& Place : *Places)
			{
				Part->Found.Add(Place.Id);
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSReturnFound %s %s: %d found (and %s always)"), *What, *PlaceId.ToString(), Part->Found.Num(), *UBSReturnSettings::Get()->DefaultPlace.ToString());
}

void UBSReturnCheats::BSReturnCooldown(float Seconds)
{
	UBSReturnSubsystem* Return = GetReturn();
	UBSReturnComponent* Part = Return ? Return->ComponentOf(GetHero(), true) : nullptr;
	if (Part && GetWorld())
	{
		Part->CooldownUntil = Seconds > 0.f ? GetWorld()->GetTimeSeconds() + Seconds : 0.0;
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturnCooldown: the button rests %.1f s more"), Seconds);
	}
}

void UBSReturnCheats::BSReturnSaveAt(float X, float Y, float Z)
{
	UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(GetPlayerController());
	const bool bWritten = Save && Save->SaveNowAt(FVector(X, Y, Z), TEXT("the test command BSReturnSaveAt"));
	UE_LOG(LogBrokenSky, Display, TEXT("BSReturnSaveAt %.0f %.0f %.0f: %s"), X, Y, Z, bWritten ? TEXT("written") : TEXT("nothing written (no slot, or no hero)"));
}

void UBSReturnCheats::BSReturnSaveOld(float X, float Y, float Z)
{
	UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(GetPlayerController());
	UBSReturnSubsystem* Return = GetReturn();
	if (!Save || !Return)
	{
		return;
	}
	// Emptied first, or the frame would carry the last file's section on as one nobody wrote.
	const bool bWiped = Save->Wipe();
	Return->SetSaveSectionRegistered(false);
	const bool bWritten = bWiped && Save->SaveNowAt(FVector(X, Y, Z), TEXT("the test command BSReturnSaveOld"));
	Return->SetSaveSectionRegistered(true);
	UE_LOG(LogBrokenSky, Display, TEXT("BSReturnSaveOld %.0f %.0f %.0f: %s"), X, Y, Z, bWritten ? TEXT("written without the section 'return'") : TEXT("nothing written (no test slot, or no hero)"));
}

void UBSReturnCheats::BSReturnRemember()
{
	const UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(GetPlayerController());
	const UBSCombatComponent* Combat = UBSCombatSubsystem::GetCombatOf(GetHero());
	Remembered = Save ? Save->DescribeSections({ TEXT("return"), TEXT("test") }) : FString();
	RememberedHealth = Combat ? Combat->GetHealth() : -1.f;
	UE_LOG(LogBrokenSky, Display, TEXT("BSReturnRemember: %d characters of sections, health %.0f"), Remembered.Len(), RememberedHealth);
}

void UBSReturnCheats::BSReturnExpectSame()
{
	const UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(GetPlayerController());
	const UBSCombatComponent* Combat = UBSCombatSubsystem::GetCombatOf(GetHero());
	const FString Now = Save ? Save->DescribeSections({ TEXT("return"), TEXT("test") }) : FString();
	const float Health = Combat ? Combat->GetHealth() : -1.f;
	if (Now != Remembered)
	{
		// The first place where they part, for the log.
		int32 At = 0;
		while (At < Now.Len() && At < Remembered.Len() && Now[At] == Remembered[At])
		{
			++At;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturnExpectSame: before ...%s..."), *Remembered.Mid(FMath::Max(At - 80, 0), 240));
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturnExpectSame: now    ...%s..."), *Now.Mid(FMath::Max(At - 80, 0), 240));
	}
	Verdict(FString::Printf(TEXT("BSReturnExpectSame: the sections (%d characters) %s, health %.0f against %.0f"), Now.Len(), Now == Remembered ? TEXT("as they were") : TEXT("changed"),
		Health, RememberedHealth), !Remembered.IsEmpty() && Now == Remembered && FMath::IsNearlyEqual(Health, RememberedHealth, 0.5f));
}

void UBSReturnCheats::BSReturnRowText(const FString& Expect)
{
	// What the row draws (the painter looks a whole text up as it draws it) and each small line.
	struct FRow
	{
		const TCHAR* Source;
		FString Shown;
	};
	const TArray<FRow> Rows = {
		{ BSLOC("Return to the village"), FBSText::Tr(BSLOC("Return to the village")) },
		{ BSLOC("Not during a fight"), FBSText::Tr(UBSReturnSubsystem::ReasonText(EBSReturnRefusal::Fight, 0.f)) },
		{ BSLOC("Returning to the village"), FBSText::Tr(UBSReturnSubsystem::ReasonText(EBSReturnRefusal::Waiting, 0.f)) },
		{ TEXT("Ready in 2 min 10 s"), UBSReturnSubsystem::ReasonText(EBSReturnRefusal::Cooldown, 130.f) },
		{ TEXT("Ready in 45 s"), UBSReturnSubsystem::ReasonText(EBSReturnRefusal::Cooldown, 45.f) } };
	const FString Language = FBSText::GetLanguage();
	bool bAll = true;
	for (const FRow& Row : Rows)
	{
		const bool bSame = Row.Shown == Row.Source;
		const bool bPass = Expect == TEXT("expect_translated") ? (!bSame && !Row.Shown.IsEmpty()) : Expect == TEXT("expect_english") ? bSame : true;
		bAll &= bPass;
		UE_LOG(LogBrokenSky, Display, TEXT("BSReturnRowText [%s] '%s' is shown as '%s'%s"), *Language, Row.Source, *Row.Shown,
			Expect.IsEmpty() ? TEXT("") : bPass ? TEXT(": yes") : TEXT(": no"));
	}
	if (!Expect.IsEmpty())
	{
		Verdict(FString::Printf(TEXT("BSReturnRowText %s (the language now: %s)"), *Expect, *Language), bAll);
	}
}
