#include "BSUITipCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatData.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSEmoteComponent.h"
#include "BSHeroPawn.h"
#include "BSInventoryComponent.h"
#include "BSItemSettings.h"
#include "BSItemSubsystem.h"
#include "BSMountComponent.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** The hero's numbers that a worn thing can change, as the game has them now. */
	struct FTipHeroNumbers
	{
		float MaxHealth = 0.f;
		float Damage = 1.f;
		float Heal = 1.f;
		float Taken = 1.f;
		float Crit = 0.f;
		float Speed = 0.f;
		float Experience = 0.f;
		float Jump = 0.f;
		float Camera = 0.f;
		/** The accessories' effects (acc-001), in percent: on a quest's experience, on his mount's top speed, his health back on a kill. */
		float QuestExperience = 0.f;
		float MountSpeed = 0.f;
		float KillHeal = 0.f;
		/** One blow of his first skill, least and most; and its mean a second over many blows, critical hits counted in. */
		float BlowMin = 0.f;
		float BlowMax = 0.f;
		float BlowPerSecond = 0.f;
		/** What a real blow of TipBlow takes from him; under 0: not struck (too little health for it). */
		float Struck = -1.f;
	};

	/** The real blow of the wear check. A hero with less than this and a half more is not struck. */
	const float TipBlow = 200.f;

	/** Every wearable some class put on in BSTipCheckWear, for BSTipCheckWearAll. */
	TSet<FName> TipWornChecked;

	FTipHeroNumbers TipMeasure(UBSCombatComponent* Combat, const UBSInventoryComponent* Bag, const ACharacter* Body, bool bStrike)
	{
		FTipHeroNumbers Numbers;
		Numbers.MaxHealth = Combat->GetMaxHealth();
		Numbers.Damage = Combat->GetDamageFactor();
		Numbers.Heal = Combat->GetHealFactor();
		Numbers.Taken = Combat->GetDamageTakenFactor();
		Numbers.Crit = Combat->GetCritChance() * 100.f;
		Numbers.Experience = Combat->GetKillExperienceFactor() * 100.f;
		const IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Body);
		Numbers.Speed = Hero ? Hero->GetTopSpeed() : 0.f;
		// The jump and the camera as the hero has them (the speed he leaves the ground at, the farthest the camera may
		// pull back), as a percent over his own: not the bag's sums of what is worn.
		const UCharacterMovementComponent* Move = Body ? Body->GetCharacterMovement() : nullptr;
		const float OwnJump = Bag->GetBaseJump();
		Numbers.Jump = (Move && OwnJump > 0.f) ? (FMath::Square(Move->JumpZVelocity / OwnJump) - 1.f) * 100.f : 0.f;
		const float OwnCamera = Bag->GetBaseCameraDistance();
		Numbers.Camera = (Hero && OwnCamera > 0.f) ? (Hero->GetMaxCameraDistance() / OwnCamera - 1.f) * 100.f : 0.f;
		// The accessories' effects as the game will apply them: the factor a quest's hand-in multiplies by, the factor on
		// the mount's top speed (BSTipCheckMount measures the speed itself), the health a kill gives back.
		Numbers.QuestExperience = (Combat->GetQuestExperienceFactor() - 1.f) * 100.f;
		Numbers.MountSpeed = Hero ? (Hero->GetGearMountSpeedScale() - 1.f) * 100.f : 0.f;
		Numbers.KillHeal = Combat->GetMaxHealth() > 0.f ? Combat->GetKillHeal() / Combat->GetMaxHealth() * 100.f : 0.f;
		for (const FBSSkillSpec& Skill : Combat->ReadSkills())
		{
			if (Skill.Slot == 1)
			{
				Combat->GetSkillDamage(Skill, Numbers.BlowMin, Numbers.BlowMax);
				const float Interval = Combat->GetAutoAttackInterval();
				const float CritMean = 1.f + Combat->GetCritChance() * (UBSCombatSettings::Get()->CritMultiplier - 1.f);
				Numbers.BlowPerSecond = Interval > 0.f ? (Numbers.BlowMin + Numbers.BlowMax) * 0.5f * FMath::Max(Skill.Hits, 1) * CritMean / Interval : 0.f;
				break;
			}
		}
		if (bStrike && Combat->GetMaxHealth() >= TipBlow * 1.25f && !Combat->IsGuarding() && Combat->GetAbsorb() <= 0.f)
		{
			// A real blow, through the path every blow takes; then whole again.
			Combat->SetHealthForTest(Combat->GetMaxHealth());
			Numbers.Struck = Combat->ApplyDamage(TipBlow, nullptr, TEXT("tip_check"), false);
			Combat->SetHealthForTest(Combat->GetMaxHealth());
		}
		return Numbers;
	}

	/** The tooltip's fact of an accessory's "Equip:" line, by the effect's kind; none for a kind it has no line for. */
	FName TipEffectFact(FName EffectKind)
	{
		static const TMap<FName, FName> Facts = {
			{ TEXT("jump_height"), TEXT("equip.jump_pct") }, { TEXT("camera_distance"), TEXT("equip.camera_pct") },
			{ TEXT("quest_xp"), TEXT("equip.quest_xp_pct") }, { TEXT("mount_speed"), TEXT("equip.mount_speed_pct") },
			{ TEXT("kill_heal"), TEXT("equip.kill_heal_pct") } };
		const FName* Fact = Facts.Find(EffectKind);
		return Fact ? *Fact : NAME_None;
	}

	/** One comparison of the wear check: what the tooltip told against what the game did. Adds its words to Line; false when they differ. */
	bool TipSame(const FBSUITooltip& Tip, const TCHAR* Fact, float Real, float Tolerance, const TCHAR* Words, FString& Line, FString& Wrong)
	{
		const float Told = Tip.FactOr(FName(Fact), 0.f);
		if (!FMath::IsNearlyZero(Told, 0.001f) || !FMath::IsNearlyZero(Real, Tolerance))
		{
			Line += FString::Printf(TEXT(" %s %+.1f"), Words, Real);
		}
		if (FMath::Abs(Told - Real) <= Tolerance)
		{
			return true;
		}
		Wrong += FString::Printf(TEXT(" %s: the tooltip says %+.2f, the game did %+.2f;"), Words, Told, Real);
		return false;
	}

	/** The lines of a tooltip as they are drawn, in the player's language, with marks for what a text file cannot show. */
	void TipLinesShown(const FBSUITooltip& Tip, TArray<FString>& OutLines)
	{
		static const FName Gain(TEXT("ok"));
		static const FName Loss(TEXT("danger"));
		OutLines.Add(FBSText::Tr(Tip.Title));
		for (const FBSUITooltipLine& Line : Tip.Lines)
		{
			if (Line.bSection)
			{
				OutLines.Add(FString());
			}
			FString Row = FBSText::Tr(Line.Text).TrimStartAndEnd();
			if (Line.Silver >= 0)
			{
				Row += FString::Printf(TEXT(" %d (silver coin)"), Line.Silver);
			}
			if (Line.bItalic)
			{
				Row = TEXT("*") + Row + TEXT("*");
			}
			if (!Line.Right.IsEmpty())
			{
				Row += TEXT("   ...   ") + FBSText::Tr(Line.Right);
			}
			if (Line.ColorToken == Gain)
			{
				Row = TEXT("[+] ") + Row;
			}
			else if (Line.ColorToken == Loss)
			{
				Row = TEXT("[-] ") + Row;
			}
			OutLines.Add(Row);
		}
	}
}

void UBSUITipCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSUITipCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSUITipCheats>(Manager));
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

bool UBSUITipCheats::FindHero(const TCHAR* Command, UBSUISubsystem*& OutUI, UBSCombatComponent*& OutCombat, UBSInventoryComponent*& OutBag, ACharacter*& OutBody) const
{
	const APlayerController* Controller = GetPlayerController();
	OutBody = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	OutUI = Controller ? UBSUISubsystem::Get(Controller) : nullptr;
	OutCombat = OutBody ? OutBody->FindComponentByClass<UBSCombatComponent>() : nullptr;
	OutBag = OutBody ? UBSItemSubsystem::GetInventoryOf(OutBody) : nullptr;
	if (!OutUI || !OutCombat || !OutBag)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, there is no hero with a bag and the interface yet"), Command);
		return false;
	}
	// Every command here reads the items' and the skills' rules too.
	if (!UBSItemSubsystem::Get(OutUI) || !UBSCombatSubsystem::Get(OutUI))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the items' or the combat's rules are not there"), Command);
		return false;
	}
	return true;
}

bool UBSUITipCheats::BuildTip(UBSUISubsystem* UI, FName Id, FBSUITooltip& Out) const
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(UI);
	FBSItemSpec Spec;
	if (Items && Items->GetItemSpec(Id, Spec))
	{
		// As the bag shows it: with the last line, what a right click does.
		if (!UI->BuildItemTooltipById(Id, 1, Out))
		{
			return false;
		}
		UI->AddItemClickHint(Id, 1, Out);
		return true;
	}
	return UI->BuildSkillTooltip(Id, Out);
}

// ------------------------------------------------------------------------------------------------ what is worn

void UBSUITipCheats::BSTipCheckWear()
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckWear"), UI, Combat, Bag, Body))
	{
		return;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(UI);
	int32 Checked = 0;
	int32 Skipped = 0;
	int32 Faults = 0;
	for (const FName& ItemId : Items->GetItemOrder())
	{
		FBSItemSpec Spec;
		if (!Items->GetItemSpec(ItemId, Spec) || Spec.EquipSlot == EBSEquipSlot::None)
		{
			continue;
		}
		const FString Who = FString::Printf(TEXT("BSTipCheckWear %s (%s) on a level %d %s"), *ItemId.ToString(), *Spec.Name, Combat->GetLevel(), *Combat->GetClassId().ToString());
		const EBSItemResult Can = Bag->CanWearItem(ItemId);
		if (Can != EBSItemResult::Done)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s: not put on (%s)"), *Who, *UBSInventoryComponent::ResultText(Can));
			++Skipped;
			continue;
		}
		const bool bHisOwn = Bag->GetWorn(Spec.EquipSlot) == ItemId;
		if (bHisOwn && Bag->Unequip(Spec.EquipSlot) != EBSItemResult::Done)
		{
			// His own piece is taken off first, so that the tooltip tells what putting it on does; it stays on afterwards.
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the piece he wears could not be taken off (a full bag?)"), *Who);
			++Faults;
			continue;
		}
		const FName WornBefore = Bag->GetWorn(Spec.EquipSlot);

		// What the tooltip tells, then the hero as he is.
		FBSUITooltip Tip;
		UI->BuildItemTooltipById(ItemId, 1, Tip);
		const FTipHeroNumbers Before = TipMeasure(Combat, Bag, Body, true);

		// Put it on, as a right click in the bag does. One that did not go into a slot (a full bag) waits: it is taken back
		// out at once, and nothing of his is touched (the judge's read of 3 Dec: a copy of his own must not stand in for it).
		if (!bHisOwn && Bag->AddItem(ItemId, 1) > 0)
		{
			Bag->RemoveItem(ItemId, 1);
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it did not go into the bag (a full bag?)"), *Who);
			++Faults;
			continue;
		}
		const int32 Slot = Bag->FindSlotOf(ItemId);
		const EBSItemResult Worn = Slot >= 0 ? Bag->EquipFromSlot(Slot) : EBSItemResult::BagFull;
		if (Worn != EBSItemResult::Done)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it could not be put on (%s)"), *Who, *UBSInventoryComponent::ResultText(Worn));
			if (!bHisOwn)
			{
				Bag->RemoveItem(ItemId, 1);
			}
			++Faults;
			continue;
		}
		const FTipHeroNumbers After = TipMeasure(Combat, Bag, Body, true);

		FString Line;
		FString Wrong;
		TipSame(Tip, TEXT("if.health"), After.MaxHealth - Before.MaxHealth, 0.5f, TEXT("health"), Line, Wrong);
		TipSame(Tip, TEXT("if.damage_pct"), Before.Damage > 0.f ? (After.Damage / Before.Damage - 1.f) * 100.f : 0.f, 0.06f, TEXT("damage %"), Line, Wrong);
		TipSame(Tip, TEXT("if.healing_pct"), Before.Heal > 0.f ? (After.Heal / Before.Heal - 1.f) * 100.f : 0.f, 0.06f, TEXT("healing %"), Line, Wrong);
		TipSame(Tip, TEXT("if.taken_pct"), Before.Taken > 0.f ? (After.Taken / Before.Taken - 1.f) * 100.f : 0.f, 0.06f, TEXT("damage taken %"), Line, Wrong);
		TipSame(Tip, TEXT("if.crit_pct"), After.Crit - Before.Crit, 0.06f, TEXT("critical chance"), Line, Wrong);
		TipSame(Tip, TEXT("if.speed_pct"), Before.Speed > 0.f ? (After.Speed / Before.Speed - 1.f) * 100.f : 0.f, 0.06f, TEXT("speed %"), Line, Wrong);
		TipSame(Tip, TEXT("if.xp_pct"), After.Experience - Before.Experience, 0.06f, TEXT("experience %"), Line, Wrong);
		TipSame(Tip, TEXT("if.jump_pct"), After.Jump - Before.Jump, 0.06f, TEXT("jump %"), Line, Wrong);
		TipSame(Tip, TEXT("if.camera_pct"), After.Camera - Before.Camera, 0.06f, TEXT("camera %"), Line, Wrong);
		TipSame(Tip, TEXT("if.quest_xp_pct"), After.QuestExperience - Before.QuestExperience, 0.06f, TEXT("quest experience %"), Line, Wrong);
		TipSame(Tip, TEXT("if.mount_speed_pct"), After.MountSpeed - Before.MountSpeed, 0.06f, TEXT("mounted speed %"), Line, Wrong);
		TipSame(Tip, TEXT("if.kill_heal_pct"), After.KillHeal - Before.KillHeal, 0.06f, TEXT("health back on a kill %"), Line, Wrong);
		if (Before.Struck > 0.f && After.Struck > 0.f)
		{
			// The real blows: each is a whole number, so the two together may be a point off what the shares say.
			const float Told = Tip.FactOr(TEXT("if.taken_pct"), 0.f);
			const float Wanted = Before.Struck * (1.f + Told / 100.f);
			Line += FString::Printf(TEXT(" a blow of %.0f took %.0f, then %.0f"), TipBlow, Before.Struck, After.Struck);
			if (FMath::Abs(After.Struck - Wanted) > 1.01f)
			{
				Wrong += FString::Printf(TEXT(" a real blow of %.0f took %.0f before and %.0f with it on; the tooltip's %+.1f%% makes %.1f;"), TipBlow, Before.Struck, After.Struck, Told, Wanted);
			}
		}
		if (Tip.HasFact(TEXT("weapon.min")))
		{
			// The weapon's line tells one blow of its class's first skill. For a hero of that class it is his own first skill now.
			TArray<FName> Classes;
			Bag->GetWearClasses(ItemId, Classes);
			if (Classes.Num() == 0 || Classes.Contains(Combat->GetClassId()))
			{
				Line += FString::Printf(TEXT(" one blow %.0f - %.0f every %.1f s"), After.BlowMin, After.BlowMax, Combat->GetAutoAttackInterval());
				// Its comparison (weapons-002): a blow's middle and the damage a second, against what his hand held.
				TipSame(Tip, TEXT("if.weapon_hit"), ((After.BlowMin + After.BlowMax) - (Before.BlowMin + Before.BlowMax)) * 0.5f, 0.06f, TEXT("damage per hit"), Line, Wrong);
				TipSame(Tip, TEXT("if.weapon_dps"), After.BlowPerSecond - Before.BlowPerSecond, 0.06f, TEXT("damage per second"), Line, Wrong);
				if (!FMath::IsNearlyEqual(Tip.FactOr(TEXT("weapon.min")), After.BlowMin, 0.01f) || !FMath::IsNearlyEqual(Tip.FactOr(TEXT("weapon.max")), After.BlowMax, 0.01f)
					|| !FMath::IsNearlyEqual(Tip.FactOr(TEXT("weapon.speed")), Combat->GetAutoAttackInterval(), 0.01f))
				{
					Wrong += FString::Printf(TEXT(" the weapon's line says %.0f - %.0f every %.1f s, his first skill does %.0f - %.0f every %.1f s;"), Tip.FactOr(TEXT("weapon.min")),
						Tip.FactOr(TEXT("weapon.max")), Tip.FactOr(TEXT("weapon.speed")), After.BlowMin, After.BlowMax, Combat->GetAutoAttackInterval());
				}
			}
		}
		// Every stat of the design's row has its line, with the row's number.
		for (const FBSItemStat& Stat : Spec.Stats)
		{
			const FName Fact = Stat.Stat == EBSItemStat::Armour ? FName(TEXT("armour")) : FName(*FString::Printf(TEXT("stat.%d"), static_cast<int32>(Stat.Stat)));
			if (!Tip.HasFact(Fact) || !FMath::IsNearlyEqual(Tip.FactOr(Fact), Stat.Value, 0.001f))
			{
				Wrong += FString::Printf(TEXT(" the design's stat %d is %+.0f and the tooltip's line says %s;"), static_cast<int32>(Stat.Stat), Stat.Value,
					Tip.HasFact(Fact) ? *FString::SanitizeFloat(Tip.FactOr(Fact)) : TEXT("nothing"));
			}
		}
		// And its effect has its "Equip:" line, with the row's number (acc-001).
		if (Spec.EffectPercent > 0.f)
		{
			const FName EffectFact = TipEffectFact(Spec.EffectKind);
			if (EffectFact.IsNone() || !Tip.HasFact(EffectFact) || !FMath::IsNearlyEqual(Tip.FactOr(EffectFact), Spec.EffectPercent, 0.001f))
			{
				Wrong += FString::Printf(TEXT(" the design's effect %s is +%.0f%% and the tooltip's line says %s;"), *Spec.EffectKind.ToString(), Spec.EffectPercent,
					(!EffectFact.IsNone() && Tip.HasFact(EffectFact)) ? *FString::SanitizeFloat(Tip.FactOr(EffectFact)) : TEXT("nothing"));
			}
		}
		if (Spec.Stats.Num() == 0 && Spec.EffectPercent <= 0.f && !Tip.HasFact(TEXT("weapon.min")))
		{
			Wrong += TEXT(" it can be worn and does nothing;");
		}

		// Off again, and what was worn before back on: the hero is as he was. (His own piece stays on.)
		if (!bHisOwn)
		{
			const int32 Back = WornBefore.IsNone() ? INDEX_NONE : Bag->FindSlotOf(WornBefore);
			if (!WornBefore.IsNone() && Back >= 0)
			{
				Bag->EquipFromSlot(Back);
			}
			else
			{
				Bag->Unequip(Spec.EquipSlot);
			}
			Bag->RemoveItem(ItemId, 1);
			const FTipHeroNumbers Again = TipMeasure(Combat, Bag, Body, false);
			if (Bag->GetWorn(Spec.EquipSlot) != WornBefore || !FMath::IsNearlyEqual(Again.MaxHealth, Before.MaxHealth, 0.01f) || !FMath::IsNearlyEqual(Again.Damage, Before.Damage, 0.0001f)
				|| !FMath::IsNearlyEqual(Again.Taken, Before.Taken, 0.0001f) || !FMath::IsNearlyEqual(Again.Speed, Before.Speed, 0.01f))
			{
				Wrong += TEXT(" taking it off did not leave him as he was;");
			}
		}

		++Checked;
		if (Wrong.IsEmpty())
		{
			// Only a piece whose every number was right counts as covered (BSTipCheckWearAll).
			TipWornChecked.Add(ItemId);
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, the game did what the tooltip told:%s"), *Who, Line.IsEmpty() ? TEXT(" no number of his changed") : *Line);
		}
		else
		{
			++Faults;
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO,%s (measured:%s)"), *Who, *Wrong, *Line);
		}
	}
	Combat->SetHealthForTest(Combat->GetMaxHealth());
	UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckWear: %d worn and compared, %d this hero may not wear, %d wrong"), Checked, Skipped, Faults);
	if (Checked == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckWear: NO, nothing was worn"));
	}
}

namespace
{
	/**
	 * Put one item on for a check of its effect (acc-001): given into the bag if he has none, then worn as a right click
	 * does. OutWornBefore: what was in its place; bOutGiven: whether the bag got it for this. False (with an Error line)
	 * when it could not be worn.
	 */
	bool TipPutOn(UBSInventoryComponent* Bag, FName ItemId, const FBSItemSpec& Spec, const FString& Who, FName& OutWornBefore, bool& bOutGiven)
	{
		OutWornBefore = Bag->GetWorn(Spec.EquipSlot);
		bOutGiven = false;
		if (OutWornBefore == ItemId)
		{
			return true;
		}
		if (Bag->FindSlotOf(ItemId) < 0)
		{
			if (Bag->AddItem(ItemId, 1) > 0)
			{
				Bag->RemoveItem(ItemId, 1);
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it did not go into the bag (a full bag?)"), *Who);
				return false;
			}
			bOutGiven = true;
		}
		const int32 Slot = Bag->FindSlotOf(ItemId);
		const EBSItemResult Worn = Slot >= 0 ? Bag->EquipFromSlot(Slot) : EBSItemResult::BagFull;
		if (Worn != EBSItemResult::Done)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it could not be put on (%s)"), *Who, *UBSInventoryComponent::ResultText(Worn));
			if (bOutGiven)
			{
				Bag->RemoveItem(ItemId, 1);
			}
			return false;
		}
		return true;
	}

	/** Undo TipPutOn: what was in its place goes back on, and a given item leaves the bag. */
	void TipTakeOff(UBSInventoryComponent* Bag, FName ItemId, const FBSItemSpec& Spec, FName WornBefore, bool bGiven)
	{
		if (WornBefore == ItemId)
		{
			return;
		}
		const int32 Back = WornBefore.IsNone() ? INDEX_NONE : Bag->FindSlotOf(WornBefore);
		if (Back >= 0)
		{
			Bag->EquipFromSlot(Back);
		}
		else
		{
			Bag->Unequip(Spec.EquipSlot);
		}
		if (bGiven)
		{
			Bag->RemoveItem(ItemId, 1);
		}
	}
}

void UBSUITipCheats::BSTipCheckKill(FName ItemId)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckKill"), UI, Combat, Bag, Body))
	{
		return;
	}
	FBSItemSpec Spec;
	if (!UBSItemSubsystem::Get(UI)->GetItemSpec(ItemId, Spec) || Spec.EquipSlot == EBSEquipSlot::None)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckKill %s: NO, no such wearable"), *ItemId.ToString());
		return;
	}
	UBSCombatComponent* Target = Combat->GetTarget();
	const FString Who = FString::Printf(TEXT("BSTipCheckKill %s (%s) on a level %d %s"), *ItemId.ToString(), *Spec.Name, Combat->GetLevel(), *Combat->GetClassId().ToString());
	if (!Target || Target->IsDead() || !Target->GetCreatureSpec())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, he has no living creature as his target"), *Who);
		return;
	}
	FName WornBefore;
	bool bGiven = false;
	if (!TipPutOn(Bag, ItemId, Spec, Who, WornBefore, bGiven))
	{
		return;
	}
	FBSUITooltip Tip;
	UI->BuildItemTooltipById(ItemId, 1, Tip);
	const float Told = Tip.FactOr(TEXT("equip.kill_heal_pct"), 0.f);
	const int32 LevelBefore = Combat->GetLevel();
	Combat->SetHealthForTest(FMath::RoundToFloat(Combat->GetMaxHealth() * 0.5f));
	const float Before = Combat->GetHealth();
	const FString Victim = Target->GetUnitName();
	Target->ApplyDamage(1000000.f, Combat, TEXT("tip_check_kill"), false);
	const float Gained = Combat->GetHealth() - Before;
	const float Wanted = FMath::Min(Combat->GetMaxHealth() * Told / 100.f, Combat->GetMaxHealth() - Before);
	const FString Line = FString::Printf(TEXT("%s killed: health %.1f of %.0f, then %.1f (+%.1f); the tooltip's +%.0f%% of %.0f makes +%.1f"), *Victim, Before,
		Combat->GetMaxHealth(), Combat->GetHealth(), Gained, Told, Combat->GetMaxHealth(), Wanted);
	if (!Target->IsDead())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the target did not die"), *Who);
	}
	else if (Combat->GetLevel() != LevelBefore)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the kill raised his level (which fills his health): run it at the top level"), *Who);
	}
	else if (Told <= 0.f)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, its tooltip has no \"health back on a kill\" line; %s"), *Who, *Line);
	}
	else if (FMath::Abs(Gained - Wanted) > 0.05f)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Who, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Who, *Line);
	}
	TipTakeOff(Bag, ItemId, Spec, WornBefore, bGiven);
	Combat->SetHealthForTest(Combat->GetMaxHealth());
}

void UBSUITipCheats::BSTipCheckMount(FName ItemId)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckMount"), UI, Combat, Bag, Body))
	{
		return;
	}
	FBSItemSpec Spec;
	if (!UBSItemSubsystem::Get(UI)->GetItemSpec(ItemId, Spec) || Spec.EquipSlot == EBSEquipSlot::None)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckMount %s: NO, no such wearable"), *ItemId.ToString());
		return;
	}
	const FString Who = FString::Printf(TEXT("BSTipCheckMount %s (%s)"), *ItemId.ToString(), *Spec.Name);
	const UBSMountComponent* Mount = Body->FindComponentByClass<UBSMountComponent>();
	const IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Body);
	if (!Mount || !Hero || !Mount->IsMounted())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the hero is not on his mount"), *Who);
		return;
	}
	// Nothing worn that speeds a mount, first: the share is then the item's alone.
	const float Before = Hero->GetTopSpeed();
	FName WornBefore;
	bool bGiven = false;
	if (!TipPutOn(Bag, ItemId, Spec, Who, WornBefore, bGiven))
	{
		return;
	}
	FBSUITooltip Tip;
	UI->BuildItemTooltipById(ItemId, 1, Tip);
	const float After = Hero->GetTopSpeed();
	TipTakeOff(Bag, ItemId, Spec, WornBefore, bGiven);
	const float Again = Hero->GetTopSpeed();
	const float Told = Tip.FactOr(TEXT("equip.mount_speed_pct"), 0.f);
	const float Rose = Before > 0.f ? (After / Before - 1.f) * 100.f : 0.f;
	const FString Line = FString::Printf(TEXT("on the mount his top speed %.1f cm/s, with it %.1f (%+.2f%%), off again %.1f; the tooltip says %+.0f%%"), Before, After, Rose, Again, Told);
	if (Told <= 0.f || FMath::Abs(Rose - Told) > 0.06f || !FMath::IsNearlyEqual(Again, Before, 0.01f))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Who, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Who, *Line);
	}
}

void UBSUITipCheats::BSTipCheckWearAll()
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckWearAll"), UI, Combat, Bag, Body))
	{
		return;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(UI);
	int32 Wearables = 0;
	FString Missing;
	for (const FName& ItemId : Items->GetItemOrder())
	{
		FBSItemSpec Spec;
		if (Items->GetItemSpec(ItemId, Spec) && Spec.EquipSlot != EBSEquipSlot::None)
		{
			++Wearables;
			if (!TipWornChecked.Contains(ItemId))
			{
				Missing += TEXT(" ") + ItemId.ToString();
			}
		}
	}
	if (Missing.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckWearAll: yes, each of the design's %d wearables was worn and compared by some hero"), Wearables);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckWearAll: NO, of %d wearables nobody wore with every number right:%s"), Wearables, *Missing);
	}
	// The next suite begins with nothing covered.
	TipWornChecked.Reset();
}

// ------------------------------------------------------------------------------------------------ what is used

void UBSUITipCheats::BSTipCheckUse(FName ItemId)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckUse"), UI, Combat, Bag, Body))
	{
		return;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(UI);
	FBSItemSpec Spec;
	if (!Items->GetItemSpec(ItemId, Spec) || !Spec.bUsable || Spec.EquipSlot != EBSEquipSlot::None)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckUse %s: NO, the design has no such thing to use"), *ItemId.ToString());
		return;
	}
	const FString Who = FString::Printf(TEXT("BSTipCheckUse %s (%s)"), *ItemId.ToString(), *Spec.Name);
	if (Bag->CountOf(ItemId) <= 0)
	{
		Bag->AddItem(ItemId, 1);
	}
	FBSUITooltip Tip;
	UI->BuildItemTooltipById(ItemId, Bag->CountOf(ItemId), Tip);
	const float HealNow = Tip.FactOr(TEXT("use.heal_now"));
	const float HealOver = Tip.FactOr(TEXT("use.heal_over"));
	const float HealSeconds = Tip.FactOr(TEXT("use.heal_seconds"));
	const float Cooldown = Tip.FactOr(TEXT("use.cooldown"));
	const int32 BagSlots = FMath::RoundToInt32(Tip.FactOr(TEXT("use.bag_slots")));
	const bool bConsumed = Tip.FactOr(TEXT("use.consumed")) > 0.f;
	if (HealNow > 0.f || HealOver > 0.f)
	{
		// Low, so that nothing is lost at the top.
		Combat->SetHealthForTest(1.f);
	}
	TArray<FBSBagSlot> SlotsBefore;
	Bag->GetSlots(SlotsBefore);
	const int32 CountBefore = Bag->CountOf(ItemId);
	const float HealthBefore = Combat->GetHealth();
	const EBSItemResult Result = Bag->UseSlot(Bag->FindSlotOf(ItemId));
	if (Result != EBSItemResult::Done)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it could not be used (%s)"), *Who, *UBSInventoryComponent::ResultText(Result));
		return;
	}
	FString Line;
	FString Wrong;
	if (HealNow > 0.f)
	{
		const float Rose = Combat->GetHealth() - HealthBefore;
		Line += FString::Printf(TEXT(" health +%.0f at once"), Rose);
		if (!FMath::IsNearlyEqual(Rose, FMath::RoundToFloat(HealNow), 0.01f))
		{
			Wrong += FString::Printf(TEXT(" the tooltip says %.0f health at once, he got %.0f;"), HealNow, Rose);
		}
	}
	const float Wait = Bag->GetUseCooldownLeft(ItemId);
	Line += FString::Printf(TEXT(" a wait of %.1f s"), Wait);
	if (!FMath::IsNearlyEqual(Wait, Cooldown, 0.11f))
	{
		Wrong += FString::Printf(TEXT(" the tooltip says a cooldown of %.1f s, the wait is %.1f s;"), Cooldown, Wait);
	}
	if (!Spec.CooldownGroup.IsNone())
	{
		// Every thing that shares the wait waits as long.
		for (const FName& OtherId : Items->GetItemOrder())
		{
			FBSItemSpec Other;
			if (OtherId != ItemId && Items->GetItemSpec(OtherId, Other) && Other.CooldownGroup == Spec.CooldownGroup && !FMath::IsNearlyEqual(Bag->GetUseCooldownLeft(OtherId), Wait, 0.01f))
			{
				Wrong += FString::Printf(TEXT(" %s shares the wait and waits %.1f s;"), *OtherId.ToString(), Bag->GetUseCooldownLeft(OtherId));
			}
		}
	}
	TArray<FBSBagSlot> SlotsAfter;
	Bag->GetSlots(SlotsAfter);
	if (BagSlots > 0 || SlotsAfter.Num() != SlotsBefore.Num())
	{
		Line += FString::Printf(TEXT(" the bag %d slots, then %d"), SlotsBefore.Num(), SlotsAfter.Num());
		if (SlotsAfter.Num() - SlotsBefore.Num() != BagSlots)
		{
			Wrong += FString::Printf(TEXT(" the tooltip says %d slots more, the bag got %d;"), BagSlots, SlotsAfter.Num() - SlotsBefore.Num());
		}
	}
	const int32 Gone = CountBefore - Bag->CountOf(ItemId);
	Line += FString::Printf(TEXT(" %d used up"), Gone);
	if (Gone != (bConsumed ? 1 : 0))
	{
		Wrong += FString::Printf(TEXT(" the tooltip says %s, %d went;"), bConsumed ? TEXT("one is used up") : TEXT("it is not used up"), Gone);
	}
	if (const FName* Emote = UBSItemSettings::Get()->ToyEmotes.Find(ItemId))
	{
		// A toy whose use is an emote: the hero is in it now (the use plays it at once, ABSPlayerController::HandleItemUsed).
		const UBSEmoteComponent* Emotes = Body->FindComponentByClass<UBSEmoteComponent>();
		const FName Playing = Emotes ? Emotes->GetWanted() : NAME_None;
		Line += FString::Printf(TEXT(" the emote now: %s"), Playing.IsNone() ? TEXT("none") : *Playing.ToString());
		if (Playing != *Emote)
		{
			Wrong += FString::Printf(TEXT(" the tooltip says it plays /%s, the hero shows %s;"), *Emote->ToString(), Playing.IsNone() ? TEXT("no emote") : *Playing.ToString());
		}
	}
	if (Cooldown > 0.f)
	{
		// A second use at once is refused while the wait runs: nothing goes, nothing is restored.
		const bool bAdded = Bag->CountOf(ItemId) <= 0;
		if (bAdded)
		{
			Bag->AddItem(ItemId, 1);
		}
		const int32 CountAgain = Bag->CountOf(ItemId);
		const float HealthAgain = Combat->GetHealth();
		const EBSItemResult Again = Bag->UseSlot(Bag->FindSlotOf(ItemId));
		Line += FString::Printf(TEXT(" a second use at once: %s"), *UBSInventoryComponent::ResultText(Again));
		if (Again == EBSItemResult::Done || Bag->CountOf(ItemId) != CountAgain || Combat->GetHealth() > HealthAgain + 0.01f)
		{
			Wrong += TEXT(" a second use during the wait was not refused;");
		}
		if (bAdded)
		{
			Bag->RemoveItem(ItemId, 1);
		}
	}
	if (Wrong.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, the game did what the tooltip told:%s"), *Who, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO,%s (measured:%s)"), *Who, *Wrong, *Line);
	}
	if (HealOver > 0.f && HealSeconds > 0.f)
	{
		// Health over time: looked at twice on the way and once after its last second. The tooltip's points over its
		// seconds make so much a second.
		TWeakObjectPtr<UBSCombatComponent> WeakCombat(Combat);
		const float Started = Combat->GetWorld()->GetTimeSeconds();
		for (const float Share : { 0.5f, 0.9f, 1.05f })
		{
			FTimerHandle Handle;
			Combat->GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakCombat, Who, HealthBefore, HealOver, HealSeconds, Started, Share]()
			{
				const UBSCombatComponent* Now = WeakCombat.Get();
				if (!Now)
				{
					return;
				}
				const float Passed = Now->GetWorld()->GetTimeSeconds() - Started;
				const float Rose = Now->GetHealth() - HealthBefore;
				// Out of a fight a hero also gets his breath back (UBSCombatSettings::RegenShare of his health a second):
				// not the food's, and not in its tooltip; added here, and nothing is counted past his whole health.
				const float Breath = Now->IsInCombat() ? 0.f : Now->GetMaxHealth() * UBSCombatSettings::Get()->RegenShare * Passed;
				const float Wanted = FMath::Min(HealOver * FMath::Min(Passed / HealSeconds, 1.f) + Breath, Now->GetMaxHealth() - HealthBefore);
				// A frame's worth of healing either way, and the rounding of what is shown.
				const float Slack = HealOver / HealSeconds * 0.25f + 1.f;
				if (FMath::Abs(Rose - Wanted) <= Slack)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, after %.1f s of %.0f s his health rose by %.1f (the tooltip's %.0f over %.0f s, with %.1f of his own breath, make %.1f by now)"), *Who, Passed, HealSeconds, Rose, HealOver, HealSeconds, Breath, Wanted);
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, after %.1f s of %.0f s his health rose by %.1f; the tooltip's %.0f over %.0f s, with %.1f of his own breath, make %.1f by now"), *Who, Passed, HealSeconds, Rose, HealOver, HealSeconds, Breath, Wanted);
				}
			}), HealSeconds * Share, false);
		}
	}
}

// ------------------------------------------------------------------------------------------------ the skills

void UBSUITipCheats::BSTipCheckSkills(FName What, int32 AtLeast)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckSkills"), UI, Combat, Bag, Body))
	{
		return;
	}
	UBSCombatSubsystem* Rules = UBSCombatSubsystem::Get(UI);
	static const FName Begin(TEXT("begin"));
	static const FName Ward(TEXT("ward"));
	static const FName Guard(TEXT("guard"));
	static const FName Target(TEXT("target"));
	static const FName Expect(TEXT("expect"));
	static const FName Races(TEXT("races"));
	if (What == Races)
	{
		// His race's ability, whichever race he is when he uses it (skills_races changes his race from step to step):
		// HandleCast reads its tooltip at the use.
		SkillTips.Reset();
		SkillHits.Reset();
		SkillHeals.Reset();
		SkillEffects.Reset();
		SkillCasts.Reset();
		SkillFaults = 0;
		bRaceWatch = true;
		if (UBSCombatComponent* Old = Watched.Get())
		{
			Old->OnCastStarted.RemoveDynamic(this, &UBSUITipCheats::HandleCast);
		}
		Rules->OnHit.AddUniqueDynamic(this, &UBSUITipCheats::HandleHit);
		Rules->OnHeal.AddUniqueDynamic(this, &UBSUITipCheats::HandleHeal);
		Combat->OnCastStarted.AddUniqueDynamic(this, &UBSUITipCheats::HandleCast);
		Watched = Combat;
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills races: the race's ability of %s is watched from now on, its tooltip read at each use"), *Combat->GetUnitName());
		return;
	}
	if (What == Begin)
	{
		bRaceWatch = false;
		SkillTips.Reset();
		SkillHits.Reset();
		SkillHeals.Reset();
		SkillEffects.Reset();
		SkillCasts.Reset();
		SkillFaults = 0;
		TArray<FBSSkillView> Views;
		Combat->GetSkillViews(Views);
		FString Read;
		// His class's skills: his race's ability (slot 7 since skills-001) is not used by these tests, and its numbers are
		// measured by skills_races.
		const FBSRaceSpec* Race = Combat->GetRace();
		const FName RaceAbility = Race ? Race->Ability.Id : NAME_None;
		for (const FBSSkillView& View : Views)
		{
			FBSUITooltip Tip;
			if (View.bKnown && View.Spec.Id != RaceAbility && UI->BuildSkillTooltip(View.Spec.Id, Tip))
			{
				SkillTips.Add(View.Spec.Id, Tip);
				Read += FString::Printf(TEXT(" %s"), *View.Spec.Name);
				if (Tip.HasFact(TEXT("damage.min")))
				{
					Read += FString::Printf(TEXT(" (%.0f - %.0f, critical %.0f - %.0f)"), Tip.FactOr(TEXT("damage.min")), Tip.FactOr(TEXT("damage.max")), Tip.FactOr(TEXT("crit.min")), Tip.FactOr(TEXT("crit.max")));
				}
				if (Tip.HasFact(TEXT("heal.min")))
				{
					Read += FString::Printf(TEXT(" (heals %.0f - %.0f)"), Tip.FactOr(TEXT("heal.min")), Tip.FactOr(TEXT("heal.max")));
				}
				Read += TEXT(";");
			}
		}
		if (UBSCombatComponent* Old = Watched.Get())
		{
			Old->OnCastStarted.RemoveDynamic(this, &UBSUITipCheats::HandleCast);
		}
		Rules->OnHit.AddUniqueDynamic(this, &UBSUITipCheats::HandleHit);
		Rules->OnHeal.AddUniqueDynamic(this, &UBSUITipCheats::HandleHeal);
		Combat->OnCastStarted.AddUniqueDynamic(this, &UBSUITipCheats::HandleCast);
		Watched = Combat;
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills begin: a level %d %s; the tooltips of %d skills read:%s%s"), Combat->GetLevel(), *Combat->GetClassId().ToString(), SkillTips.Num(), *Read,
			RaceAbility.IsNone() ? TEXT("") : *FString::Printf(TEXT(" (not his race's %s: skills_races)"), *RaceAbility.ToString()));
		// His race's ability is not measured here, but it must have a tooltip (the judge's read of the answers).
		FBSUITooltip RaceTip;
		if (!RaceAbility.IsNone() && !UI->BuildSkillTooltip(RaceAbility, RaceTip))
		{
			++SkillFaults;
			UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills begin: NO, his race's ability %s has no tooltip"), *RaceAbility.ToString());
		}
		if (SkillTips.Num() == 0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills begin: NO, he knows no skill"));
		}
		return;
	}
	if (What == Ward)
	{
		for (const TPair<FName, FBSUITooltip>& Each : SkillTips)
		{
			if (Each.Value.HasFact(TEXT("absorb")))
			{
				const float Told = Each.Value.FactOr(TEXT("absorb"));
				if (FMath::IsNearlyEqual(Combat->GetAbsorb(), Told, 0.01f))
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills ward: yes, his shell soaks up %.0f, as the tooltip of %s told"), Combat->GetAbsorb(), *Each.Key.ToString());
				}
				else
				{
					++SkillFaults;
					UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills ward: NO, his shell soaks up %.0f; the tooltip of %s says %.0f"), Combat->GetAbsorb(), *Each.Key.ToString(), Told);
				}
				SkillEffects.FindOrAdd(Each.Key) += 1;
				return;
			}
		}
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills ward: NO, no skill of his tells of a shell"));
		return;
	}
	if (What == Guard)
	{
		for (const TPair<FName, FBSUITooltip>& Each : SkillTips)
		{
			if (Each.Value.HasFact(TEXT("guard.less_pct")))
			{
				const float Less = Each.Value.FactOr(TEXT("guard.less_pct"));
				const float Seconds = Each.Value.FactOr(TEXT("guard.seconds"));
				const float Left = Combat->GetGuardLeft();
				Combat->SetHealthForTest(Combat->GetMaxHealth());
				const float Struck = Combat->ApplyDamage(100.f, nullptr, TEXT("tip_check"), false);
				Combat->SetHealthForTest(Combat->GetMaxHealth());
				const float Wanted = FMath::Max(FMath::RoundToFloat(100.f * Combat->GetDamageTakenFactor() * (1.f - Less / 100.f)), 1.f);
				if (Combat->IsGuarding() && FMath::IsNearlyEqual(Struck, Wanted, 0.01f) && Left <= Seconds + 0.01f && Left > Seconds - 2.f)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills guard: yes, a blow of 100 took %.0f (the tooltip of %s: %.0f%% less), and the guard has %.1f s of its %.0f s left"), Struck, *Each.Key.ToString(), Less, Left, Seconds);
				}
				else
				{
					++SkillFaults;
					UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills guard: NO, a blow of 100 took %.0f where the tooltip of %s (%.0f%% less) makes %.0f; the guard has %.1f s left of the %.0f s told (%s)"), Struck,
						*Each.Key.ToString(), Less, Wanted, Left, Seconds, Combat->IsGuarding() ? TEXT("guarding") : TEXT("not guarding"));
				}
				SkillEffects.FindOrAdd(Each.Key) += 1;
				return;
			}
		}
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills guard: NO, no skill of his tells of a guard"));
		return;
	}
	if (What == Target)
	{
		// The skill of the slot named, and what it left on his target a moment ago.
		const UBSCombatComponent* Aimed = Combat->GetTarget();
		const FBSSkillSpec* Skill = Combat->ReadSkills().FindByPredicate([AtLeast](const FBSSkillSpec& Each) { return Each.Slot == AtLeast; });
		const FBSUITooltip* Tip = Skill ? SkillTips.Find(Skill->Id) : nullptr;
		if (!Aimed || !Tip)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills target %d: NO, %s"), AtLeast, !Aimed ? TEXT("he has no target") : TEXT("no tooltip was read for the skill of that slot"));
			return;
		}
		FString Line;
		FString Wrong;
		// The command comes a moment after the blow: the time left is a little under what was told, never over.
		const auto Hold = [&Line, &Wrong](const TCHAR* Words, float Told, float Left)
		{
			if (Told <= 0.f)
			{
				return;
			}
			Line += FString::Printf(TEXT(" %s %.1f s left of %.1f s"), Words, Left, Told);
			if (Left > Told + 0.01f || Left < Told - 1.5f)
			{
				Wrong += FString::Printf(TEXT(" the tooltip says %s for %.1f s, the target has %.1f s left;"), Words, Told, Left);
			}
		};
		Hold(TEXT("stunned"), Tip->FactOr(TEXT("stun.seconds")), Aimed->GetStunLeft());
		Hold(TEXT("held"), Tip->FactOr(TEXT("root.seconds")), Aimed->GetRootLeft());
		Hold(TEXT("slowed"), Tip->FactOr(TEXT("slow.seconds")), Aimed->GetSlowLeft());
		if (Tip->HasFact(TEXT("slow.pct")))
		{
			const float Slower = (1.f - Aimed->GetSpeedShare()) * 100.f;
			Line += FString::Printf(TEXT(" %.0f%% slower"), Slower);
			if (!FMath::IsNearlyEqual(Slower, Tip->FactOr(TEXT("slow.pct")), 0.1f))
			{
				Wrong += FString::Printf(TEXT(" the tooltip says %.0f%% slower, the target is %.0f%% slower;"), Tip->FactOr(TEXT("slow.pct")), Slower);
			}
		}
		if (Line.IsEmpty())
		{
			Wrong += TEXT(" its tooltip tells of no stun, hold or slow;");
		}
		SkillEffects.FindOrAdd(Skill->Id) += 1;
		if (Wrong.IsEmpty())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills target %d (%s): yes, on %s:%s"), AtLeast, *Skill->Name, *Aimed->GetUnitName(), *Line);
		}
		else
		{
			++SkillFaults;
			UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills target %d (%s): NO,%s (on %s:%s)"), AtLeast, *Skill->Name, *Wrong, *Aimed->GetUnitName(), *Line);
		}
		return;
	}
	if (What == Expect)
	{
		// Every skill read at begin, each told thing apart (the judge's read of 3 Dec: one of six cuts, or a circle's
		// damage without its healing, must not do for the whole).
		FString Counts;
		FString Missing;
		for (const TPair<FName, FBSUITooltip>& Each : SkillTips)
		{
			const FBSUITooltip& Tip = Each.Value;
			const int32 Casts = SkillCasts.FindRef(Each.Key);
			const int32 Hits = SkillHits.FindRef(Each.Key);
			const int32 Heals = SkillHeals.FindRef(Each.Key);
			const int32 Effects = SkillEffects.FindRef(Each.Key);
			Counts += FString::Printf(TEXT(" %s used %d, hits %d, heals %d, effects %d;"), *Each.Key.ToString(), Casts, Hits, Heals, Effects);
			FString Short;
			if (Casts < AtLeast)
			{
				Short += FString::Printf(TEXT(" used %d"), Casts);
			}
			const int32 HitsWanted = Tip.HasFact(TEXT("damage.min")) ? AtLeast * FMath::Max(FMath::RoundToInt32(Tip.FactOr(TEXT("damage.hits"), 1.f)), 1)
				: (Tip.HasFact(TEXT("ground.damage")) ? AtLeast : 0);
			if (Hits < HitsWanted)
			{
				Short += FString::Printf(TEXT(" hits %d of %d"), Hits, HitsWanted);
			}
			if ((Tip.HasFact(TEXT("heal.min")) || Tip.HasFact(TEXT("ground.heal"))) && Heals < AtLeast)
			{
				Short += FString::Printf(TEXT(" heals %d"), Heals);
			}
			const bool bEffect = Tip.HasFact(TEXT("absorb")) || Tip.HasFact(TEXT("guard.less_pct")) || Tip.HasFact(TEXT("burst.share")) || Tip.FactOr(TEXT("stun.seconds")) > 0.f
				|| Tip.FactOr(TEXT("root.seconds")) > 0.f || Tip.FactOr(TEXT("slow.seconds")) > 0.f;
			if (bEffect && Effects < AtLeast)
			{
				Short += FString::Printf(TEXT(" effects %d"), Effects);
			}
			if (!Short.IsEmpty())
			{
				Missing += FString::Printf(TEXT(" %s (%s);"), *Each.Key.ToString(), *Short.TrimStart());
			}
		}
		if (SkillFaults == 0 && Missing.IsEmpty() && SkillTips.Num() > 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills expect %d: yes, everything that landed was what its tooltip told; measured:%s"), AtLeast, *Counts);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills expect %d: NO, %d wrong; measured fewer than %d times:%s; measured:%s"), AtLeast, SkillFaults, AtLeast,
				Missing.IsEmpty() ? TEXT(" none") : *Missing, Counts.IsEmpty() ? TEXT(" nothing (no begin?)") : *Counts);
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills %s: NO, say begin, races, ward, guard, target or expect"), *What.ToString());
}

void UBSUITipCheats::BSTipCheckWeapon(FName ItemId, float RuleMin, float RuleMax)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipCheckWeapon"), UI, Combat, Bag, Body))
	{
		return;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(UI);
	UBSCombatSubsystem* Rules = UBSCombatSubsystem::Get(UI);
	const FString Who = FString::Printf(TEXT("BSTipCheckWeapon %s on a level %d %s"), *ItemId.ToString(), Combat->GetLevel(), *Combat->GetClassId().ToString());
	FBSItemSpec Spec;
	if (!Items || !Rules || !Items->GetItemSpec(ItemId, Spec) || Spec.EquipSlot != EBSEquipSlot::MainHand)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, there is no such weapon"), *Who);
		return;
	}
	// In his hand, as a right click in the bag puts it there.
	if (Bag->GetWorn(EBSEquipSlot::MainHand) != ItemId)
	{
		if (Bag->FindSlotOf(ItemId) < 0 && Bag->AddItem(ItemId, 1) > 0)
		{
			Bag->RemoveItem(ItemId, 1);
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it did not go into the bag (a full bag?)"), *Who);
			return;
		}
		const int32 Slot = Bag->FindSlotOf(ItemId);
		const EBSItemResult Worn = Slot >= 0 ? Bag->EquipFromSlot(Slot) : EBSItemResult::BagFull;
		if (Worn != EBSItemResult::Done)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, it could not be put on (%s)"), *Who, *UBSInventoryComponent::ResultText(Worn));
			return;
		}
	}
	// What its tooltip tells, and his first skill's own tooltip, which the hits are compared with.
	FBSUITooltip ItemTip;
	UI->BuildItemTooltipById(ItemId, 1, ItemTip);
	const FBSSkillSpec* First = Combat->ReadSkills().FindByPredicate([](const FBSSkillSpec& Each) { return Each.Slot == 1; });
	FBSUITooltip Told;
	if (!ItemTip.HasFact(TEXT("weapon.min")) || !First || !UI->BuildSkillTooltip(First->Id, Told))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Who, !ItemTip.HasFact(TEXT("weapon.min")) ? TEXT("its tooltip tells no blow") : TEXT("his first skill has no tooltip"));
		return;
	}
	const float Least = ItemTip.FactOr(TEXT("weapon.min"));
	const float Most = ItemTip.FactOr(TEXT("weapon.max"));
	FString Wrong;
	if (!FMath::IsNearlyEqual(Told.FactOr(TEXT("damage.min")), Least, 0.01f) || !FMath::IsNearlyEqual(Told.FactOr(TEXT("damage.max")), Most, 0.01f))
	{
		Wrong += FString::Printf(TEXT(" the tooltip of %s says %.0f - %.0f;"), *First->Name, Told.FactOr(TEXT("damage.min")), Told.FactOr(TEXT("damage.max")));
	}
	if (RuleMin >= 0.f && (!FMath::IsNearlyEqual(RuleMin, Least, 0.01f) || !FMath::IsNearlyEqual(RuleMax, Most, 0.01f)))
	{
		Wrong += FString::Printf(TEXT(" the weapon's rule makes %.0f - %.0f;"), RuleMin, RuleMax);
	}
	// The hits from now on are held to the weapon's own line: a critical hit is a blow times CritMultiplier, rounded (AddHit).
	const float Multiplier = UBSCombatSettings::Get()->CritMultiplier;
	const float CritLeast = FMath::RoundToFloat(Least * Multiplier);
	const float CritMost = FMath::RoundToFloat(Most * Multiplier);
	Told.Facts.RemoveAll([](const TPair<FName, float>& Each)
	{
		return Each.Key == TEXT("damage.min") || Each.Key == TEXT("damage.max") || Each.Key == TEXT("crit.min") || Each.Key == TEXT("crit.max");
	});
	Told.Fact(TEXT("damage.min"), Least);
	Told.Fact(TEXT("damage.max"), Most);
	Told.Fact(TEXT("crit.min"), CritLeast);
	Told.Fact(TEXT("crit.max"), CritMost);
	bRaceWatch = false;
	SkillTips.Reset();
	SkillHits.Reset();
	SkillHeals.Reset();
	SkillEffects.Reset();
	SkillCasts.Reset();
	SkillFaults = Wrong.IsEmpty() ? 0 : 1;
	SkillTips.Add(First->Id, Told);
	if (UBSCombatComponent* Old = Watched.Get())
	{
		Old->OnCastStarted.RemoveDynamic(this, &UBSUITipCheats::HandleCast);
	}
	Rules->OnHit.AddUniqueDynamic(this, &UBSUITipCheats::HandleHit);
	Rules->OnHeal.AddUniqueDynamic(this, &UBSUITipCheats::HandleHeal);
	Combat->OnCastStarted.AddUniqueDynamic(this, &UBSUITipCheats::HandleCast);
	Watched = Combat;
	const FString Line = FString::Printf(TEXT("%s (%s) in his hand, power %.4f: its tooltip says %.0f - %.0f with %s (critical %.0f - %.0f)%s; every hit is compared with it from now on"),
		*Spec.Name, *ItemId.ToString(), Bag->GetWeaponPower(), Least, Most, *First->Name, CritLeast, CritMost,
		RuleMin >= 0.f ? *FString::Printf(TEXT(", the rule %.0f - %.0f"), RuleMin, RuleMax) : TEXT(""));
	if (Wrong.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Who, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO,%s (%s)"), *Who, *Wrong, *Line);
	}
}

void UBSUITipCheats::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	const FBSUITooltip* Tip = (Source && Source == Watched.Get()) ? SkillTips.Find(SkillId) : nullptr;
	if (!Tip || !Target)
	{
		return;
	}
	// What lands is what is left after the target's own protection; the tooltip's range is before it. A target with any
	// (worn armour, a guard, a shell) is not compared: the check is made on creatures, which have none.
	if (!FMath::IsNearlyEqual(Target->GetDamageTakenFactor(), 1.f, 0.0001f) || Target->IsGuarding() || Target->GetAbsorb() > 0.f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills: %s on %s not compared: the target has armour, a guard or a shell"), *SkillId.ToString(), *Target->GetUnitName());
		return;
	}
	const bool bGround = Tip->HasFact(TEXT("ground.damage"));
	const float Least = bGround ? Tip->FactOr(TEXT("ground.damage")) : bCritical ? Tip->FactOr(TEXT("crit.min")) : Tip->FactOr(TEXT("damage.min"));
	const float Most = bGround ? Tip->FactOr(TEXT("ground.damage")) : bCritical ? Tip->FactOr(TEXT("crit.max")) : Tip->FactOr(TEXT("damage.max"));
	// The blow that kills takes only what was left: it can be under the least.
	const bool bRight = Amount <= Most + 0.01f && (bKilled || Amount >= Least - 0.01f);
	SkillHits.FindOrAdd(SkillId) += 1;
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills: %s took %.0f from %s%s: yes, the tooltip says %.0f - %.0f%s"), *Target->GetUnitName(), Amount, *SkillId.ToString(), bCritical ? TEXT(" (critical)") : TEXT(""),
			Least, Most, bGround ? TEXT(" a second") : TEXT(""));
	}
	else
	{
		++SkillFaults;
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills: NO, %s took %.0f from %s%s; the tooltip says %.0f - %.0f%s"), *Target->GetUnitName(), Amount, *SkillId.ToString(), bCritical ? TEXT(" (critical)") : TEXT(""),
			Least, Most, bGround ? TEXT(" a second") : TEXT(""));
	}
	// A stun, a hold or a slow it leaves: read on the next frame, when the hit's effects are all on the target.
	if (Tip->FactOr(TEXT("stun.seconds")) > 0.f || Tip->FactOr(TEXT("root.seconds")) > 0.f || Tip->FactOr(TEXT("slow.seconds")) > 0.f)
	{
		const float Stun = Tip->FactOr(TEXT("stun.seconds"));
		const float Root = Tip->FactOr(TEXT("root.seconds"));
		const float Slow = Tip->FactOr(TEXT("slow.seconds"));
		const float SlowPct = Tip->FactOr(TEXT("slow.pct"));
		TWeakObjectPtr<UBSCombatComponent> WeakTarget(Target);
		TWeakObjectPtr<UBSUITipCheats> WeakThis(this);
		Target->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([WeakThis, WeakTarget, SkillId, Stun, Root, Slow, SlowPct]()
		{
			UBSUITipCheats* Self = WeakThis.Get();
			const UBSCombatComponent* On = WeakTarget.Get();
			if (!Self || !On || On->IsDead())
			{
				return;
			}
			FString Line;
			FString Wrong;
			const auto Hold = [&Line, &Wrong](const TCHAR* Words, float Told, float Left)
			{
				if (Told <= 0.f)
				{
					return;
				}
				Line += FString::Printf(TEXT(" %s %.2f s left of %.1f s"), Words, Left, Told);
				if (Left > Told + 0.01f || Left < Told - 0.5f)
				{
					Wrong += FString::Printf(TEXT(" the tooltip says %s for %.1f s, the target has %.2f s left a frame after the hit;"), Words, Told, Left);
				}
			};
			Hold(TEXT("stunned"), Stun, On->GetStunLeft());
			Hold(TEXT("held"), Root, On->GetRootLeft());
			Hold(TEXT("slowed"), Slow, On->GetSlowLeft());
			if (Slow > 0.f)
			{
				const float Slower = (1.f - On->GetSpeedShare()) * 100.f;
				Line += FString::Printf(TEXT(" %.0f%% slower"), Slower);
				if (!FMath::IsNearlyEqual(Slower, SlowPct, 0.1f))
				{
					Wrong += FString::Printf(TEXT(" the tooltip says %.0f%% slower, the target is %.0f%% slower;"), SlowPct, Slower);
				}
			}
			Self->SkillEffects.FindOrAdd(SkillId) += 1;
			if (Wrong.IsEmpty())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills: %s on %s: yes, as the tooltip told:%s"), *SkillId.ToString(), *On->GetUnitName(), *Line);
			}
			else
			{
				++Self->SkillFaults;
				UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills: NO, %s on %s:%s (measured:%s)"), *SkillId.ToString(), *On->GetUnitName(), *Wrong, *Line);
			}
		}));
	}
}

void UBSUITipCheats::HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId)
{
	const FBSUITooltip* Tip = (Source && Source == Watched.Get()) ? SkillTips.Find(SkillId) : nullptr;
	if (!Tip || !Target)
	{
		return;
	}
	const bool bGround = Tip->HasFact(TEXT("ground.heal"));
	const float Least = bGround ? Tip->FactOr(TEXT("ground.heal")) : Tip->FactOr(TEXT("heal.min"));
	const float Most = bGround ? Tip->FactOr(TEXT("ground.heal")) : Tip->FactOr(TEXT("heal.max"));
	// A heal that fills him up gives only what was missing: it can be under the least.
	const bool bFull = Target->GetHealth() >= Target->GetMaxHealth();
	const bool bRight = Amount <= Most + 0.01f && (bFull || Amount >= Least - 0.01f);
	SkillHeals.FindOrAdd(SkillId) += 1;
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills: %s got %.0f health from %s: yes, the tooltip says %.0f - %.0f%s%s"), *Target->GetUnitName(), Amount, *SkillId.ToString(), Least, Most,
			bGround ? TEXT(" a second") : TEXT(""), bFull ? TEXT(" (it filled him up)") : TEXT(""));
	}
	else
	{
		++SkillFaults;
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills: NO, %s got %.0f health from %s; the tooltip says %.0f - %.0f%s"), *Target->GetUnitName(), Amount, *SkillId.ToString(), Least, Most, bGround ? TEXT(" a second") : TEXT(""));
	}
}

void UBSUITipCheats::HandleCast(UBSCombatComponent* Unit, FName SkillId, float Seconds)
{
	// BSTipCheckSkills races: his race's ability, read as it is used (his race now is the one it is used as).
	if (bRaceWatch && Unit && Unit == Watched.Get() && !SkillTips.Contains(SkillId))
	{
		const FBSRaceSpec* Race = Unit->GetRace();
		UBSUISubsystem* UI = UBSUISubsystem::Get(Unit);
		if (Race && Race->Ability.Id == SkillId)
		{
			FBSUITooltip Read;
			if (UI && UI->BuildSkillTooltip(SkillId, Read))
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills races: the tooltip of %s (%s) read:%s%s%s%s cooldown %.0f s"), *SkillId.ToString(), *Race->Name,
					Read.HasFact(TEXT("damage.min")) ? *FString::Printf(TEXT(" damage %.0f - %.0f;"), Read.FactOr(TEXT("damage.min")), Read.FactOr(TEXT("damage.max"))) : TEXT(""),
					Read.HasFact(TEXT("heal.min")) ? *FString::Printf(TEXT(" heals %.0f;"), Read.FactOr(TEXT("heal.min"))) : TEXT(""),
					Read.HasFact(TEXT("absorb")) ? *FString::Printf(TEXT(" soaks up %.0f;"), Read.FactOr(TEXT("absorb"))) : TEXT(""),
					Read.HasFact(TEXT("guard.less_pct")) ? *FString::Printf(TEXT(" %.0f%% less damage;"), Read.FactOr(TEXT("guard.less_pct"))) : Read.HasFact(TEXT("burst.share")) ? *FString::Printf(TEXT(" hurts x%.2f;"), Read.FactOr(TEXT("burst.share"))) : TEXT(""),
					Read.FactOr(TEXT("cooldown")));
				SkillTips.Add(SkillId, Read);
			}
			else
			{
				++SkillFaults;
				UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills races: NO, %s (%s) has no tooltip"), *SkillId.ToString(), *Race->Name);
			}
		}
	}
	const FBSUITooltip* Tip = (Unit && Unit == Watched.Get()) ? SkillTips.Find(SkillId) : nullptr;
	if (!Tip)
	{
		return;
	}
	SkillCasts.FindOrAdd(SkillId) += 1;
	// A shell, a guard or a burst of his own: compared on the next frame, when the use has laid it (races only; the
	// ward and guard commands do it for begin).
	if (bRaceWatch && (Tip->HasFact(TEXT("absorb")) || Tip->HasFact(TEXT("guard.less_pct")) || Tip->HasFact(TEXT("burst.share"))))
	{
		const FBSUITooltip Told = *Tip;
		const TWeakObjectPtr<UBSCombatComponent> WeakUnit(Unit);
		const TWeakObjectPtr<UBSUITipCheats> WeakThis(this);
		Unit->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([WeakThis, WeakUnit, SkillId, Told]()
		{
			UBSUITipCheats* Self = WeakThis.Get();
			const UBSCombatComponent* On = WeakUnit.Get();
			if (!Self || !On)
			{
				return;
			}
			FString Line;
			bool bRight = true;
			if (Told.HasFact(TEXT("absorb")))
			{
				const float Seconds = Told.FactOr(TEXT("absorb.seconds"));
				bRight &= FMath::IsNearlyEqual(On->GetAbsorb(), Told.FactOr(TEXT("absorb")), 0.5f) && On->GetAbsorbSecondsLeft() <= Seconds + 0.01f && On->GetAbsorbSecondsLeft() > Seconds - 1.f;
				Line += FString::Printf(TEXT(" a shell of %.0f with %.1f s left (told %.0f for %.0f s);"), On->GetAbsorb(), On->GetAbsorbSecondsLeft(), Told.FactOr(TEXT("absorb")), Seconds);
			}
			if (Told.HasFact(TEXT("guard.less_pct")))
			{
				const float Seconds = Told.FactOr(TEXT("guard.seconds"));
				bRight &= On->IsGuarding() && On->GetGuardLeft() <= Seconds + 0.01f && On->GetGuardLeft() > Seconds - 1.f;
				Line += FString::Printf(TEXT(" a guard with %.1f s left (told %.0f%% less for %.0f s; the blow is measured by the race test);"), On->GetGuardLeft(), Told.FactOr(TEXT("guard.less_pct")), Seconds);
			}
			if (Told.HasFact(TEXT("burst.share")))
			{
				const float Seconds = Told.FactOr(TEXT("burst.seconds"));
				bRight &= FMath::IsNearlyEqual(On->GetDamageBuffMultiplier(), Told.FactOr(TEXT("burst.share")), 0.001f) && On->GetDamageBuffLeft() <= Seconds + 0.01f && On->GetDamageBuffLeft() > Seconds - 1.f;
				Line += FString::Printf(TEXT(" what he does hurts x%.2f with %.1f s left (told x%.2f for %.0f s);"), On->GetDamageBuffMultiplier(), On->GetDamageBuffLeft(), Told.FactOr(TEXT("burst.share")), Seconds);
			}
			Self->SkillEffects.FindOrAdd(SkillId) += 1;
			if (bRight)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills races: %s laid what its tooltip told:%s"), *SkillId.ToString(), *Line);
			}
			else
			{
				++Self->SkillFaults;
				UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills races: NO, %s laid other than its tooltip told:%s"), *SkillId.ToString(), *Line);
			}
		}));
	}
	// The wait that begins with the use (UBSCombatComponent::StartSkill sets it before it says the use began): the
	// tooltip's cooldown, where that is longer than the pause after any skill. One that does not begin is wrong too.
	UBSCombatSubsystem* Rules = UBSCombatSubsystem::Get(Unit);
	const float Cooldown = Tip->FactOr(TEXT("cooldown"));
	if (Rules && Cooldown > Rules->GetData().GlobalCooldown)
	{
		TArray<FBSSkillView> Views;
		Unit->GetSkillViews(Views);
		const FBSSkillView* View = Views.FindByPredicate([SkillId](const FBSSkillView& Each) { return Each.Spec.Id == SkillId; });
		if (View && View->CooldownLeft > 0.f && FMath::IsNearlyEqual(View->CooldownTotal, Cooldown, 0.01f) && View->CooldownLeft >= Cooldown - 0.1f)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills: %s waits %.1f s from its use: yes, the tooltip's cooldown"), *SkillId.ToString(), View->CooldownTotal);
		}
		else
		{
			++SkillFaults;
			UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills: NO, %s began with a wait of %.1f s (%.1f s left); the tooltip says a cooldown of %.1f s"), *SkillId.ToString(),
				View ? View->CooldownTotal : 0.f, View ? View->CooldownLeft : 0.f, Cooldown);
		}
	}
	const float Told = Tip->FactOr(TEXT("cast"));
	if (FMath::IsNearlyEqual(Seconds, Told, 0.01f))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipCheckSkills: the cast of %s takes %.1f s: yes, the tooltip's"), *SkillId.ToString(), Seconds);
	}
	else
	{
		++SkillFaults;
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipCheckSkills: NO, the cast of %s takes %.1f s; the tooltip says %.1f s"), *SkillId.ToString(), Seconds, Told);
	}
}

// ------------------------------------------------------------------------------------------------ the texts

void UBSUITipCheats::BSTipExport(const FString& Name)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipExport"), UI, Combat, Bag, Body))
	{
		return;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(UI);
	const FString Language = FBSText::GetLanguage();
	FString Text;
	int32 Count = 0;
	// Machine-readable, for the tool that lays the languages side by side (game/Tools/Items/tooltips.py): a line
	// "## item <id>" or "## skill <id>", then the tooltip's lines, then an empty line and "--".
	Text += FString::Printf(TEXT("# Tooltips in the language \"%s\", for a level %d %s\n\n"), *Language, Combat->GetLevel(), *Combat->GetClassId().ToString());
	for (const FName& ItemId : Items->GetItemOrder())
	{
		FBSItemSpec Spec;
		FBSUITooltip Tip;
		if (!Items->GetItemSpec(ItemId, Spec) || !BuildTip(UI, ItemId, Tip))
		{
			continue;
		}
		TArray<FString> Lines;
		TipLinesShown(Tip, Lines);
		Text += FString::Printf(TEXT("## item %s\n"), *ItemId.ToString());
		Text += FString::Join(Lines, TEXT("\n")) + TEXT("\n\n--\n\n");
		++Count;
	}
	int32 Skills = 0;
	for (const FBSSkillSpec& Skill : Combat->ReadSkills())
	{
		FBSUITooltip Tip;
		if (!UI->BuildSkillTooltip(Skill.Id, Tip))
		{
			continue;
		}
		TArray<FString> Lines;
		TipLinesShown(Tip, Lines);
		Text += FString::Printf(TEXT("## skill %s\n"), *Skill.Id.ToString());
		Text += FString::Join(Lines, TEXT("\n")) + TEXT("\n\n--\n\n");
		++Skills;
	}
	const FString Folder = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Rounds"));
	IFileManager::Get().MakeDirectory(*Folder, true);
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(Folder, FString::Printf(TEXT("%s_%s_%s.md"), *Name, *Combat->GetClassId().ToString(), *Language)));
	const bool bWritten = FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (bWritten && Count > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipExport: the tooltips of %d items and %d skills, in \"%s\", written to %s"), Count, Skills, *Language, *Path);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipExport: NO, %d items and %d skills; the file %s %s"), Count, Skills, *Path, bWritten ? TEXT("was written") : TEXT("could not be written"));
	}
}

void UBSUITipCheats::BSTipShow(FName Id)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipShow"), UI, Combat, Bag, Body))
	{
		return;
	}
	FBSUITooltip Tip;
	if (!BuildTip(UI, Id, Tip))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipShow %s: NO, no item and no skill has that id"), *Id.ToString());
		return;
	}
	TArray<FString> Lines;
	TipLinesShown(Tip, Lines);
	UE_LOG(LogBrokenSky, Display, TEXT("BSTipShow %s: %d lines"), *Id.ToString(), Lines.Num());
	for (const FString& Line : Lines)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipShow |%s"), *Line);
	}
	FString Facts;
	for (const TPair<FName, float>& Fact : Tip.Facts)
	{
		Facts += FString::Printf(TEXT(" %s=%s"), *Fact.Key.ToString(), *FString::SanitizeFloat(Fact.Value));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSTipShow %s: facts:%s"), *Id.ToString(), Facts.IsEmpty() ? TEXT(" none") : *Facts);
}

void UBSUITipCheats::BSTipExpect(FName Id, const FString& Words, int32 Wanted)
{
	UBSUISubsystem* UI = nullptr;
	UBSCombatComponent* Combat = nullptr;
	UBSInventoryComponent* Bag = nullptr;
	ACharacter* Body = nullptr;
	if (!FindHero(TEXT("BSTipExpect"), UI, Combat, Bag, Body))
	{
		return;
	}
	FBSUITooltip Tip;
	if (!BuildTip(UI, Id, Tip))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipExpect %s: NO, no item and no skill has that id"), *Id.ToString());
		return;
	}
	const FString Sought = Words.Replace(TEXT("_"), TEXT(" "));
	TArray<FString> Lines;
	TipLinesShown(Tip, Lines);
	const FString* Found = Lines.FindByPredicate([&Sought](const FString& Line) { return Line.Contains(Sought, ESearchCase::CaseSensitive); });
	if ((Found != nullptr) == (Wanted != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTipExpect %s '%s' %d: yes%s"), *Id.ToString(), *Sought, Wanted, Found ? *FString::Printf(TEXT(", the line '%s'"), **Found) : TEXT(", no line has it"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSTipExpect %s '%s' %d: NO, %s; the tooltip is: %s"), *Id.ToString(), *Sought, Wanted, Found ? *FString::Printf(TEXT("the line '%s' has it"), **Found) : TEXT("no line has it"),
			*FString::Join(Lines, TEXT(" / ")));
	}
}
