#include "BSActionSubsystem.h"
#include "BSActionTestCheats.h"
#include "BrokenSky.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroPawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

void UBSActionCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSActionCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSActionCheats>(Manager));
			Manager->AddCheatManagerExtension(NewObject<UBSActionTestCheats>(Manager));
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

UBSActionSubsystem* UBSActionCheats::Action() const
{
	return UBSActionSubsystem::Get(GetPlayerController());
}

UBSCombatComponent* UBSActionCheats::Foe() const
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetPlayerController());
	TArray<UBSCombatComponent*> Near;
	if (Combat && Combat->GetPlayerCombat())
	{
		Combat->GetHostilesNear(Combat->GetPlayerCombat(), 9000.f, Near);
	}
	return Near.Num() > 0 ? Near[0] : nullptr;
}

void UBSActionCheats::BSAction(int32 Mode)
{
	if (UBSActionSubsystem* On = Action())
	{
		On->SetOnForSession(Mode);
	}
}

void UBSActionCheats::BSAct(const FString& What, int32 Number)
{
	UBSActionSubsystem* On = Action();
	if (!On)
	{
		return;
	}
	if (What == TEXT("light")) { On->Ask(EBSActAsk::Light); }
	else if (What == TEXT("heavy")) { On->ChargeFull(); }
	else if (What == TEXT("draw")) { On->HoldAttack(true); }
	else if (What == TEXT("loose")) { On->HoldAttack(false); }
	else if (What == TEXT("dodge")) { On->Ask(EBSActAsk::Dodge); }
	else if (What == TEXT("swap")) { On->Ask(EBSActAsk::Swap); }
	else if (What == TEXT("block") || What == TEXT("aim")) { On->HoldRight(true); }
	else if (What == TEXT("wheel")) { On->Wheel(Number); }
	else if (What == TEXT("down")) { On->HoldRight(false); }
	else if (What == TEXT("skill")) { On->Ask(EBSActAsk::Skill, Number - 1); On->ConfirmPlace(); }
	else if (What == TEXT("key")) { On->Ask(EBSActAsk::Skill, Number - 1); }   // as the key does it: a ground skill only shows its circle
	else { UE_LOG(LogBrokenSky, Error, TEXT("BSAct: no such word: %s"), *What); }
}

void UBSActionCheats::BSWeapon(int32 Place, FName WeaponId)
{
	FString Why;
	UBSActionSubsystem* On = Action();
	if (On && !On->SetWeapon(Place - 1, WeaponId, &Why))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWeapon %d %s: %s"), Place, *WeaponId.ToString(), *Why);
	}
}

void UBSActionCheats::BSMastery(int32 Level)
{
	if (UBSActionSubsystem* On = Action()) { On->SetMasteryForTest(Level); }
}

void UBSActionCheats::BSLearn(const FString& Node)
{
	UBSActionSubsystem* On = Action();
	const FBSActWeapon* Weapon = On ? On->GetActive() : nullptr;
	if (!Weapon)
	{
		return;
	}
	FString Why;
	if (Node == TEXT("none"))
	{
		if (!On->Respec(Weapon->Id, &Why)) { UE_LOG(LogBrokenSky, Error, TEXT("BSLearn none: %s"), *Why); }
		return;
	}
	if (Node == TEXT("all"))
	{
		for (bool bAny = true; bAny;)
		{
			bAny = false;
			for (const FBSActNode& Each : Weapon->Nodes) { bAny |= On->Learn(Weapon->Id, Each.Id); }
		}
		return;
	}
	if (!On->Learn(Weapon->Id, FName(*Node), &Why))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLearn %s: %s"), *Node, *Why);
	}
}

void UBSActionCheats::BSActReset()
{
	UBSActionSubsystem* On = Action();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetPlayerController());
	if (UBSCombatComponent* Player = On && Combat ? Combat->GetPlayerCombat() : nullptr)
	{
		Player->Restore(Player->GetMaxHealth());
		On->ClearWaits();
		On->FillStamina();
	}
}

void UBSActionCheats::BSActStatus()
{
	if (const UBSActionSubsystem* On = Action()) { UE_LOG(LogBrokenSky, Display, TEXT("BSActStatus %s"), *On->Describe()); }
}

void UBSActionCheats::BSActAim(int32 Head)
{
	APlayerController* Controller = GetPlayerController();
	const UBSCombatComponent* At = Foe();
	if (!Controller || !At)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActAim: no foe near"));
		return;
	}
	FVector Eye;
	FRotator View;
	Controller->GetPlayerViewPoint(Eye, View);
	FVector Point = At->GetUnitLocation();
	if (Head)
	{
		Point = At->GetPlateLocation();
		const ACharacter* Body = Cast<ACharacter>(At->GetOwner());
		if (const USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr)
		{
			for (int32 Index = 0; Index < Mesh->GetNumBones(); ++Index)
			{
				if (Mesh->GetBoneName(Index).ToString().EndsWith(TEXT("head"), ESearchCase::IgnoreCase))
				{
					Point = Mesh->GetBoneLocation(Mesh->GetBoneName(Index));
					break;
				}
			}
		}
	}
	const FRotator To = (Point - Eye).Rotation();
	Controller->SetControlRotation(FRotator(To.Pitch, To.Yaw, 0.f));
}

void UBSActionCheats::BSActMark()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetPlayerController());
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	MarkedFoe = Foe();
	MarkedFoeHealth = MarkedFoe.IsValid() ? MarkedFoe->GetHealth() : 0.f;
	MarkedHealth = Player ? Player->GetHealth() : 0.f;
	MarkedSwings = Action() ? Action()->GetSwings() : 0;
}

void UBSActionCheats::BSActExpect(const FString& What, const FString& Value, const FString& More)
{
	const UBSActionSubsystem* On = Action();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetPlayerController());
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!On || !Player)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActExpect %s: NO, there is no player"), *What);
		return;
	}
	const FBSActWeapon* Weapon = On->GetActive();
	const float FoeNow = MarkedFoe.IsValid() ? MarkedFoe->GetHealth() : 0.f;
	static const TCHAR* Phases[] = { TEXT("idle"), TEXT("windup"), TEXT("recover"), TEXT("draw"), TEXT("dodge"), TEXT("swap") };
	FString Is;
	bool bYes = false;
	if (What == TEXT("on")) { Is = UBSActionSubsystem::For(Player) ? TEXT("1") : TEXT("0"); bYes = Is == Value; }
	else if (What == TEXT("phase")) { Is = Phases[static_cast<int32>(On->GetPhase())]; bYes = Is == Value; }
	else if (What == TEXT("weapon")) { Is = Weapon ? Weapon->Id.ToString() : FString(); bYes = Is == Value; }
	else if (What == TEXT("class")) { Is = Player->GetClassId().ToString(); bYes = Is == Value; }
	else if (What == TEXT("race")) { Is = Player->GetRaceId().ToString(); bYes = Is == Value; }
	else if (What == TEXT("ability")) { Is = On->GetSkillOnKey(5).ToString(); bYes = Is == Value; }
	else if (What == TEXT("swings")) { Is = FString::FromInt(On->GetSwings() - MarkedSwings); bYes = Is == Value; }
	else if (What == TEXT("blow")) { Is = FString::FromInt(On->GetChainBlow()); bYes = Is == Value; }
	else if (What == TEXT("stamina_below")) { Is = FString::SanitizeFloat(On->GetStamina()); bYes = On->GetStamina() < FCString::Atof(*Value); }
	else if (What == TEXT("foe_hurt")) { Is = FString::Printf(TEXT("%.0f of %.0f"), FoeNow, MarkedFoeHealth); bYes = MarkedFoeHealth - FoeNow >= FMath::Max(FCString::Atof(*Value), 1.f); }
	else if (What == TEXT("foe_whole")) { Is = FString::Printf(TEXT("%.0f of %.0f"), FoeNow, MarkedFoeHealth); bYes = FoeNow >= MarkedFoeHealth; }
	else if (What == TEXT("hurt")) { Is = FString::Printf(TEXT("%.0f of %.0f"), Player->GetHealth(), MarkedHealth); bYes = Player->GetHealth() < MarkedHealth; }
	else if (What == TEXT("whole")) { Is = FString::Printf(TEXT("%.0f of %.0f"), Player->GetHealth(), MarkedHealth); bYes = Player->GetHealth() >= MarkedHealth; }
	else if (What == TEXT("learned")) { Is = FString::FromInt(Weapon ? On->GetProgress(Weapon->Id).Learned.Num() : 0); bYes = Is == Value; }
	else if (What == TEXT("points")) { Is = FString::FromInt(Weapon ? On->GetPoints(Weapon->Id) : 0); bYes = Is == Value; }
	else if (What == TEXT("cooling")) { const float Left = Player->GetOwnCooldownLeft(FName(*Value)); Is = FString::SanitizeFloat(Left); bYes = Left > 0.f; }
	else if (What == TEXT("target")) { Is = Player->GetTarget() ? Player->GetTarget()->GetUnitName() : TEXT("nobody"); bYes = (Is != TEXT("nobody")) == (Value != TEXT("0")); }
	else { Is = TEXT("no such question"); }
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSActExpect %s %s: yes (%s)"), *What, *Value, *Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActExpect %s %s: NO, it is %s. %s"), *What, *Value, *Is, *On->Describe());
	}
}
