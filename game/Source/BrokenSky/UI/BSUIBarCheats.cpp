#include "BSUIBarCheats.h"
#include "BSUISettings.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "SBSHud.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** A point of a part as a point of the desktop: the part's place on the sheet, as BSUIClick finds it. */
	bool BarCheatPointOf(UBSUISubsystem* Subsystem, FName Part, float ShareX, float ShareY, FVector2f& OutAbsolute)
	{
		if (!Subsystem || !Subsystem->GetRoot().IsValid())
		{
			return false;
		}
		TArray<SBSHudRoot::FPartRect> Rects;
		Subsystem->GetRoot()->GetPartRects(Rects);
		const SBSHudRoot::FPartRect* Found = Rects.FindByPredicate([Part](const SBSHudRoot::FPartRect& Each) { return Each.Part == Part; });
		if (!Found)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSUIBar: no part '%s'"), *Part.ToString());
			return false;
		}
		OutAbsolute = Subsystem->GetRoot()->PictureToAbsolute(Found->Sheet.Min + Found->Sheet.GetSize() * FVector2f(ShareX, ShareY));
		return true;
	}

	/** Where BSUIRightPress pressed, for BSUIRightRelease. */
	FVector2f BarCheatRightAt = FVector2f::ZeroVector;
	bool bBarCheatRightHeld = false;
}

void UBSUIBarCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSUIBarCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSUIBarCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	// The HUD comes up after the player's controller made its cheat manager: add to the ones that exist already.
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

UBSUISubsystem* UBSUIBarCheats::GetSubsystem() const
{
	UBSUISubsystem* Subsystem = UBSUISubsystem::Get(this);
	if (Subsystem && !Subsystem->HasHud())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSUIBar: there is no HUD on this level yet"));
		return nullptr;
	}
	return Subsystem;
}

void UBSUIBarCheats::BSUIRightPress(FName Part, float ShareX, float ShareY)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	FVector2f Absolute;
	if (!Subsystem || !BarCheatPointOf(Subsystem, Part, ShareX, ShareY, Absolute))
	{
		return;
	}
	const FPointerEvent Down(FSlateApplicationBase::CursorPointerIndex, Absolute, Absolute, TSet<FKey>({ EKeys::RightMouseButton }), EKeys::RightMouseButton, 0.f, FModifierKeysState());
	const bool bTaken = FSlateApplication::Get().ProcessMouseButtonDownEvent(nullptr, Down);
	BarCheatRightAt = Absolute;
	bBarCheatRightHeld = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIRightPress: %s at %.3f, %.3f of it, held: %s"), *Part.ToString(), ShareX, ShareY, bTaken ? TEXT("taken by a widget") : TEXT("taken by nothing"));
}

void UBSUIBarCheats::BSUIRightMove(FName Part, float ShareX, float ShareY)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	FVector2f At;
	if (!bBarCheatRightHeld)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIRightMove: no right press is held (BSUIRightPress first)"));
		return;
	}
	if (!Subsystem || !BarCheatPointOf(Subsystem, Part, ShareX, ShareY, At))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIRightMove: no point %s %.3f, %.3f"), *Part.ToString(), ShareX, ShareY);
		return;
	}
	FSlateApplication::Get().ProcessMouseMoveEvent(FPointerEvent(FSlateApplicationBase::CursorPointerIndex, At, BarCheatRightAt, TSet<FKey>({ EKeys::RightMouseButton }), EKeys::Invalid, 0.f, FModifierKeysState()));
	BarCheatRightAt = At;
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIRightMove: to %s %.3f, %.3f, the right button still held"), *Part.ToString(), ShareX, ShareY);
}

void UBSUIBarCheats::BSUIRightRelease(FName Part, float ShareX, float ShareY)
{
	if (!bBarCheatRightHeld)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIRightRelease: no right press is held (BSUIRightPress first)"));
		return;
	}
	FVector2f At = BarCheatRightAt;
	if (!Part.IsNone())
	{
		UBSUISubsystem* Subsystem = GetSubsystem();
		if (!Subsystem || !BarCheatPointOf(Subsystem, Part, ShareX, ShareY, At))
		{
			return;
		}
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	if (At != BarCheatRightAt)
	{
		// The pointer moves there first, the button still held: what the window does with a pointer that leaves.
		Slate.ProcessMouseMoveEvent(FPointerEvent(FSlateApplicationBase::CursorPointerIndex, At, BarCheatRightAt, TSet<FKey>({ EKeys::RightMouseButton }), EKeys::Invalid, 0.f, FModifierKeysState()));
	}
	const FPointerEvent Up(FSlateApplicationBase::CursorPointerIndex, At, At, TSet<FKey>(), EKeys::RightMouseButton, 0.f, FModifierKeysState());
	const bool bTaken = Slate.ProcessMouseButtonUpEvent(Up);
	bBarCheatRightHeld = false;
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIRightRelease: let go %s: %s"), Part.IsNone() ? TEXT("where it was pressed") : *FString::Printf(TEXT("at %s %.3f, %.3f"), *Part.ToString(), ShareX, ShareY),
		bTaken ? TEXT("taken by a widget") : TEXT("taken by nothing"));
}

void UBSUIBarCheats::BSUIBarExpect(const FString& What, const FString& Value)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIBarExpect %s %s: NO, there is no HUD to ask"), *What, *Value);
		return;
	}
	const FBSUIModel& Model = Subsystem->GetModel();
	FString Key = What;
	FString Rest;
	What.Split(TEXT("."), &Key, &Rest);
	const int32 Index = Rest.IsEmpty() ? INDEX_NONE : FCString::Atoi(*Rest) - 1;
	const bool bPlace = Model.Slots.IsValidIndex(Index);
	FString Is;
	if (Key == TEXT("place") && bPlace)
	{
		const FBSUIBarPlace Place = Subsystem->GetBarPlace(Index);
		Is = !Place.SkillId.IsNone() ? Place.SkillId.ToString() : (!Place.ItemId.IsNone() ? Place.ItemId.ToString() : FString(TEXT("none")));
	}
	else if (Key == TEXT("count") && bPlace)
	{
		Is = FString::FromInt(Model.Slots[Index].Count);
	}
	else if (Key == TEXT("usable") && bPlace)
	{
		Is = Model.Slots[Index].bUsable && !Model.Slots[Index].bLocked ? TEXT("1") : TEXT("0");
	}
	else if (Key == TEXT("cooldown") && bPlace)
	{
		Is = Model.Slots[Index].CooldownLeft > 0.f ? TEXT("yes") : TEXT("no");
	}
	else if (Key == TEXT("layout"))
	{
		Is = Subsystem->DescribeBarLayout().StartsWith(TEXT("the player's own")) ? TEXT("own") : TEXT("design");
	}
	else if (Key == TEXT("skills"))
	{
		Is = Model.bSkillsOpen && Subsystem->IsPartVisible(TEXT("skills")) ? TEXT("open") : TEXT("closed");
	}
	else if (Key == TEXT("hold"))
	{
		Is = Model.SellHoldSlot != INDEX_NONE && Model.SellHoldShare > 0.f ? TEXT("ring") : TEXT("none");
	}
	else if (Key == TEXT("error"))
	{
		// The red line's words while it is drawn (the painter's own end: two seconds from the last refusal, at most
		// ErrorLineMostSeconds from the first of a run); none after that, and none while a run is silent.
		const bool bShown = !Model.ErrorText.IsEmpty() && Model.Now >= Model.ErrorStart && Model.Now < Model.ErrorLineEnd(UBSUISettings::Get()->ErrorLineMostSeconds);
		Is = bShown ? Model.ErrorText.Replace(TEXT(" "), TEXT("_")) : FString(TEXT("none"));
	}
	else if (Key == TEXT("errorline"))
	{
		// errorline shown|gone: the red line is drawn now (polish-002: a refusal said on and on keeps it up for
		// ErrorLineMostSeconds from its first showing, then it is gone while the refusal keeps coming).
		const bool bShown = !Model.ErrorText.IsEmpty() && Model.Now >= Model.ErrorStart && Model.Now < Model.ErrorLineEnd(UBSUISettings::Get()->ErrorLineMostSeconds);
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarExpect errorline: '%s', its run began %.2f s ago, last said %.2f s ago: %s"), *Model.ErrorText,
			Model.Now - Model.ErrorFirst, Model.Now - Model.ErrorStart, bShown ? TEXT("shown") : TEXT("gone"));
		Is = bShown ? TEXT("shown") : TEXT("gone");
	}
	else if (Key == TEXT("used") && !Rest.IsEmpty())
	{
		if (!CountedUnit.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSUIBarExpect used.%s: no BSUIBarUseMark came first"), *Rest);
		}
		Is = FString::FromInt(SkillUses.FindRef(FName(*Rest)));
	}
	else if (Key == TEXT("healthrose"))
	{
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
		const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
		Is = Player && HealthMark >= 0.f && Player->GetHealth() > HealthMark + 0.5f ? TEXT("yes") : TEXT("no");
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarExpect healthrose: the mark %.0f, now %.0f"), HealthMark, Player ? Player->GetHealth() : -1.f);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIBarExpect: '%s' is nothing this command knows"), *What);
		return;
	}
	if (Is == Value)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarExpect %s %s: yes"), *What, *Value);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIBarExpect %s %s: NO, it is %s"), *What, *Value, *Is);
	}
}

void UBSUIBarCheats::BSUIBarHealthMark()
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	HealthMark = Player ? Player->GetHealth() : -1.f;
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarHealthMark: %.0f"), HealthMark);
}

void UBSUIBarCheats::BSUIBarUseMark()
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (UBSCombatComponent* Was = CountedUnit.Get())
	{
		Was->OnCastStarted.RemoveDynamic(this, &UBSUIBarCheats::HandleSkillBegun);
	}
	SkillUses.Reset();
	CountedUnit = Player;
	if (!Player)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIBarUseMark: no hero to count"));
		return;
	}
	Player->OnCastStarted.AddUniqueDynamic(this, &UBSUIBarCheats::HandleSkillBegun);
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarUseMark: counting the skills %s begins"), *Player->GetUnitName());
}

void UBSUIBarCheats::HandleSkillBegun(UBSCombatComponent* Unit, FName SkillId, float Seconds)
{
	const int32 Count = ++SkillUses.FindOrAdd(SkillId);
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarUseMark: %s begun (%d since the mark)"), *SkillId.ToString(), Count);
}

void UBSUIBarCheats::BSUIBar()
{
	if (const UBSUISubsystem* Subsystem = GetSubsystem())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIBar: %s"), *Subsystem->DescribeBarLayout());
	}
}

void UBSUIBarCheats::BSUIBarReset()
{
	if (UBSUISubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ResetBarLayout();
	}
}

void UBSUIBarCheats::BSUIBarPutSkill(FName SkillId, int32 Place)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	// (A thing of the bag too, by its id: as a drag from the bag does.)
	const bool bDone = Subsystem && (SkillId.ToString().StartsWith(TEXT("it_")) ? Subsystem->PutItemOnBar(SkillId, Place - 1) : Subsystem->PutSkillOnBar(SkillId, Place - 1));
	if (bDone)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIBarPutSkill %s %d: on the bar"), *SkillId.ToString(), Place);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIBarPutSkill %s %d: NO, not put on the bar"), *SkillId.ToString(), Place);
	}
}
