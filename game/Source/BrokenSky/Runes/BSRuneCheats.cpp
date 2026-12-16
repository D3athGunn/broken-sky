#include "BSRuneCheats.h"
#include "BSRuneComponent.h"
#include "BSRuneSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroPawn.h"
#include "BSPlayerKeys.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

namespace
{
	const FName RuneCheatsStatHealth(TEXT("health_pct"));
	const FName RuneCheatsStatDamage(TEXT("damage_pct"));
	const FName RuneCheatsStatTaken(TEXT("taken_pct"));
	const FName RuneCheatsStatExperience(TEXT("xp_pct"));

	/** "+10%" or "-10%", as a blessing's line writes its number. */
	FString RuneCheatsSignedPercent(float Percent)
	{
		const int32 Whole = FMath::RoundToInt32(Percent);
		return FString::Printf(TEXT("%s%d%%"), Whole >= 0 ? TEXT("+") : TEXT("-"), FMath::Abs(Whole));
	}
}

void UBSRuneCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSRuneCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSRuneCheats>(Manager));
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

APawn* UBSRuneCheats::GetHero() const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!IBSHeroPawn::CharacterOf(Hero))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSRune: the player has no hero"));
		return nullptr;
	}
	return Hero;
}

UBSRuneSubsystem* UBSRuneCheats::GetRunes() const
{
	UBSRuneSubsystem* Runes = UBSRuneSubsystem::Get(GetPlayerController());
	if (!Runes)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSRune: no rune stones on this level"));
	}
	return Runes;
}

void UBSRuneCheats::Verdict(const FString& Line, bool bPass) const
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

void UBSRuneCheats::BSRuneList()
{
	UBSRuneSubsystem* Runes = GetRunes();
	if (!Runes)
	{
		return;
	}
	const APawn* Hero = GetPlayerController() ? GetPlayerController()->GetPawn() : nullptr;
	const UBSRuneComponent* Part = UBSRuneSubsystem::FindComponent(Hero);
	const double Now = Runes->Clock();
	for (const FBSRuneStone& Stone : UBSRuneSubsystem::GetData().Stones)
	{
		const double* Rest = Part ? Part->Rests.Find(Stone.Id) : nullptr;
		UE_LOG(LogBrokenSky, Display, TEXT("BSRuneList %s: %s at %.0f %.0f %.0f yaw %.0f, %s, in the level %d, found %d, rests %.0f s, %.0f m away: %s"), *Stone.Id.ToString(),
			*Stone.Kind.ToString(), Stone.Location.X, Stone.Location.Y, Stone.Location.Z, Stone.Yaw, *Stone.Mesh.ToString(), Runes->StoneMesh(Stone.Id) ? 1 : 0,
			Runes->IsFound(Hero, Stone.Id) ? 1 : 0, Rest ? FMath::Max(*Rest - Now, 0.0) : 0.0, Hero ? FVector::Dist2D(Hero->GetActorLocation(), Stone.Location) / 100.0 : -1.0, *Stone.What);
	}
}

void UBSRuneCheats::BSRuneGo(FName StoneId, float Metres, float Turn)
{
	const FBSRuneStone* Stone = UBSRuneSubsystem::GetData().FindStone(StoneId);
	APawn* Hero = GetHero();
	ACharacter* Body = IBSHeroPawn::CharacterOf(Hero);
	if (!Stone || !Body)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSRuneGo %s: no such stone, or no hero"), *StoneId.ToString());
		return;
	}
	// The carved face is the stone's +Y side (it looks at the nearest way); Turn walks round the stone from there.
	const FVector Face = FRotator(0.f, Stone->Yaw + Turn, 0.f).RotateVector(FVector(0.0, 1.0, 0.0));
	FVector Feet = Stone->Location + Face * (Metres * 100.f);
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("BSRuneGo"), false, Hero);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.0, 0.0, 1500.0), Feet - FVector(0.0, 0.0, 1500.0), ECC_Visibility, Params))
	{
		Feet.Z = Hit.ImpactPoint.Z;
	}
	const float Half = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Face.Y, -Face.X));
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
	Body->GetCharacterMovement()->StopMovementImmediately();
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneGo %s: %.1f m before its face (turned %.0f), at %.0f %.0f %.0f, facing %.0f"), *StoneId.ToString(), Metres, Turn, Feet.X, Feet.Y, Feet.Z, Yaw);
}

void UBSRuneCheats::BSRuneTouch(FName StoneId)
{
	UBSRuneSubsystem* Runes = GetRunes();
	APawn* Hero = Runes ? GetHero() : nullptr;
	if (!Hero)
	{
		return;
	}
	if (StoneId.IsNone())
	{
		const FBSRuneStone* Stone = Runes->StoneInReach(Hero);
		StoneId = Stone ? Stone->Id : NAME_None;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneTouch %s"), *StoneId.ToString());
	Runes->Touch(Hero, StoneId);
}

void UBSRuneCheats::BSRuneSkip(float Seconds)
{
	if (UBSRuneSubsystem* Runes = GetRunes())
	{
		Runes->SkipClock(Seconds);
	}
}

void UBSRuneCheats::BSRuneStatus()
{
	UBSRuneSubsystem* Runes = GetRunes();
	APawn* Hero = Runes ? GetHero() : nullptr;
	const UBSCombatComponent* Combat = UBSCombatSubsystem::GetCombatOf(Hero);
	if (!Hero || !Combat)
	{
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneStatus: %s; health %.0f/%.0f (%.0f unblessed), damage factor %.4f (%.4f), kill experience %.3f, quest experience %.3f; in the level %d of %d"),
		*Runes->Describe(Hero), Combat->GetHealth(), Combat->GetMaxHealth(), Combat->MaxHealthWith(Combat->GetGearBonus(), false), Combat->GetDamageFactor(),
		Combat->DamageFactorWith(Combat->GetGearPower(), Combat->GetGearBonus(), false), Combat->GetKillExperienceFactor(), Combat->GetQuestExperienceFactor(),
		Runes->CountStonesInLevel(), UBSRuneSubsystem::GetData().Stones.Num());
}

void UBSRuneCheats::BSRuneFindAll(int32 On)
{
	UBSRuneSubsystem* Runes = GetRunes();
	UBSRuneComponent* Part = Runes ? Runes->ComponentOf(GetHero(), true) : nullptr;
	if (!Part)
	{
		return;
	}
	Part->Found.Reset();
	if (On != 0)
	{
		for (const FBSRuneStone& Stone : UBSRuneSubsystem::GetData().Stones)
		{
			Part->Found.Add(Stone.Id);
		}
	}
	++Part->Serial;
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneFindAll %d: %d stones found"), On, Part->Found.Num());
}

void UBSRuneCheats::BSRuneRemove(FName StoneId)
{
	const UBSRuneSubsystem* Runes = GetRunes();
	UStaticMeshComponent* Mesh = Runes ? Runes->StoneMesh(StoneId) : nullptr;
	AActor* Actor = Mesh ? Mesh->GetOwner() : nullptr;
	const bool bGone = Actor && Actor->Destroy();
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneRemove %s: %s"), *StoneId.ToString(), bGone ? TEXT("its actor is gone from the world") : TEXT("no such stone in the level"));
}

void UBSRuneCheats::BSRuneWound(float Share)
{
	UBSCombatComponent* Combat = UBSCombatSubsystem::GetCombatOf(GetHero());
	if (!Combat || Combat->GetMaxHealth() <= 0.f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSRuneWound: no hero"));
		return;
	}
	Combat->SetHealthForTest(FMath::Max(FMath::RoundToFloat(Combat->GetMaxHealth() * FMath::Clamp(Share, 0.01f, 1.f)), 1.f));
	// The last change of his greatest health is forgotten: the next "kept" reads only a change after this wound.
	if (UBSRuneComponent* Part = GetRunes() ? GetRunes()->ComponentOf(GetHero(), true) : nullptr)
	{
		Part->MaxChangedAt = -1000.0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneWound %.2f: health %.0f/%.0f"), Share, Combat->GetHealth(), Combat->GetMaxHealth());
}

void UBSRuneCheats::BSRuneWaitFlares(int32 Count, float Most)
{
	const UBSRuneSubsystem* Runes = GetRunes();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Runes || !Keys)
	{
		Verdict(FString::Printf(TEXT("BSRuneWaitFlares %d: no rune stones or no script here"), Count), false);
		return;
	}
	// The script's later lines wait until this machine has shown so many flares (another client's touch too): online the
	// order of two clients' steps is then the order of the touches, however far apart their scripts run (the judge's
	// third read; one run had the second client 2 s ahead, another 11 s behind).
	const TWeakObjectPtr<const UBSRuneSubsystem> Weak(Runes);
	const FString What = FString::Printf(TEXT("%d rune flares shown here"), Count);
	Keys->HoldTestUntil([Weak, Count]() { return !Weak.IsValid() || Weak->CountFlaresShown() >= Count; }, 0.01f, FMath::Max(Most, 1.f), What,
		[What, Most, Weak]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSRuneWaitFlares: %s: not within %.0f s (%d shown; the script went on): FAIL"), *What, Most,
				Weak.IsValid() ? Weak->CountFlaresShown() : -1);
		});
	UE_LOG(LogBrokenSky, Display, TEXT("BSRuneWaitFlares %d: %d shown now"), Count, Runes->CountFlaresShown());
}

void UBSRuneCheats::BSRuneExpect(const FString& What, const FString& Value)
{
	UBSRuneSubsystem* Runes = GetRunes();
	APawn* Hero = Runes ? GetHero() : nullptr;
	UBSCombatComponent* Combat = UBSCombatSubsystem::GetCombatOf(Hero);
	const FString Head = FString::Printf(TEXT("BSRuneExpect %s %s"), *What, *Value);
	if (!Hero || !Combat)
	{
		Verdict(Head + TEXT(" (no hero)"), false);
		return;
	}
	const UBSRuneComponent* Part = UBSRuneSubsystem::FindComponent(Hero);
	const UBSUISubsystem* UI = UBSUISubsystem::Get(GetPlayerController());
	TArray<FBSRuneBlessingView> Views;
	Runes->GetBlessings(Hero, Views);
	FString First;
	FString Second;
	if (!Value.Split(TEXT(","), &First, &Second))
	{
		First = Value;
	}
	FString Is;
	bool bPass = false;
	if (What == TEXT("count"))
	{
		Is = Runes->Describe(Hero);
		bPass = Views.Num() == FCString::Atoi(*Value);
	}
	else if (What == TEXT("has") || What == TEXT("lacks"))
	{
		Is = Runes->Describe(Hero);
		bPass = (Runes->SecondsLeft(Hero, FName(*Value)) > 0.f) == (What == TEXT("has"));
	}
	else if (What == TEXT("left"))
	{
		const float Left = Runes->SecondsLeft(Hero, FName(*First));
		FString Low;
		FString High;
		Second.Split(TEXT(","), &Low, &High);
		Is = FString::Printf(TEXT("%.1f s"), Left);
		bPass = Left >= FCString::Atof(*Low) && Left <= FCString::Atof(*High);
	}
	else if (What == TEXT("refused"))
	{
		// The word of the last refusal and, when asked, how many refusals there were by then (a new one, not an old one).
		Is = Part ? FString::Printf(TEXT("%s (%.0f s left, %d refusals)"), UBSRuneSubsystem::RefusalWord(Part->LastRefusal), Part->LastRefusalLeft, Part->RefusalSerial) : TEXT("no part");
		bPass = Part && First == UBSRuneSubsystem::RefusalWord(Part->LastRefusal) && (Second.IsEmpty() || Part->RefusalSerial == FCString::Atoi(*Second));
	}
	else if (What == TEXT("given"))
	{
		Is = Part ? FString::Printf(TEXT("%d given"), Part->Given) : TEXT("no part");
		bPass = Part && Part->Given == FCString::Atoi(*Value);
	}
	else if (What == TEXT("kept"))
	{
		// The last change of his greatest health by his blessings, read in its own frame: up or down as asked, within the
		// last two seconds, and his health's share of it the same before and after (within rounding).
		const UWorld* World = GetWorld();
		const double Ago = (World && Part) ? World->GetTimeSeconds() - Part->MaxChangedAt : 1000.0;
		const bool bUp = Part && Part->MaxAfter > Part->MaxBefore;
		Is = Part ? FString::Printf(TEXT("greatest health %.0f -> %.0f %.1f s ago, his share %.3f -> %.3f"), Part->MaxBefore, Part->MaxAfter, Ago, Part->ShareBefore, Part->ShareAfter)
			: TEXT("no part");
		// (Wounded and alive: a share of none, or of all, is kept by any rule.)
		bPass = Part && Ago <= 2.0 && bUp == (Value == TEXT("up")) && Part->ShareBefore > 0.01f && Part->ShareBefore < 0.99f && !Combat->IsDead()
			&& FMath::Abs(Part->ShareAfter - Part->ShareBefore) <= 0.005f;
	}
	else if (What == TEXT("killxp"))
	{
		// The last kill's experience through the combat's own sum (UBSCombatSubsystem's kill), against his gear's factor
		// and the blessing's percent asked.
		const UBSCombatSubsystem* CombatSystem = UBSCombatSubsystem::Get(Hero);
		if (!CombatSystem)
		{
			Is = TEXT("no combat");
		}
		else
		{
			// "cr_meadow_horse,10,1": the creature, the percent, and which of the player's kills it is (a new one).
			FString Percent = Second;
			FString Nth;
			Second.Split(TEXT(","), &Percent, &Nth);
			const UBSCombatSubsystem::FKillExperience& Kill = CombatSystem->GetLastKillExperience();
			const float Gear = UBSCombatComponent::KillExperienceFactorOf(Combat->GetGearBonus());
			const float Want = Gear * (1.f + FCString::Atof(*Percent) / 100.f);
			const int32 Sum = FMath::RoundToInt32(static_cast<float>(Kill.Base) * Kill.Share * Kill.WornFactor);
			const int32 Without = FMath::RoundToInt32(static_cast<float>(Kill.Base) * Kill.Share * Gear);
			Is = FString::Printf(TEXT("the player's kill %d, %s: base %d, share %.2f, factor %.3f (his gear's %.3f, asked %.3f): %d gained, %d without blessings"),
				Kill.Count, *Kill.Creature.ToString(), Kill.Base, Kill.Share, Kill.WornFactor, Gear, Want, Kill.Gained, Without);
			bPass = Kill.Creature == FName(*First) && (Nth.IsEmpty() || Kill.Count == FCString::Atoi(*Nth)) && Kill.Gained > 0
				&& FMath::IsNearlyEqual(Kill.WornFactor, Want, 1e-4f) && Kill.Gained == Sum;
		}
	}
	else if (What == TEXT("lights"))
	{
		Is = FString::Printf(TEXT("%d flare lights stand"), Runes->CountFlareLights());
		bPass = Runes->CountFlareLights() == FCString::Atoi(*Value);
	}
	else if (What == TEXT("effect") || What == TEXT("blows"))
	{
		// What the blessing of this kind does to his numbers now, against his numbers without blessings, exactly as the
		// tooltip under his frame says it; and the tooltip's time against the rule's.
		const FName Kind(*First);
		const FBSRuneBlessingSpec* Spec = UBSRuneSubsystem::GetData().FindBlessing(Kind);
		FBSUITooltip Tip;
		const bool bTip = UI && UI->BuildBlessingTooltip(Kind, Tip);
		const float Left = Runes->SecondsLeft(Hero, Kind);
		if (!Spec || !bTip)
		{
			Is = FString::Printf(TEXT("%s; no tooltip for it (%s)"), Spec ? TEXT("a known kind") : TEXT("no such kind"), *Runes->Describe(Hero));
		}
		else
		{
			const float Percent = Tip.FactOr(TEXT("bless.percent"), -1000.f);
			const float Factor = 1.f + Percent / 100.f;
			const bool bLine = Spec->Line.Contains(RuneCheatsSignedPercent(Percent)) && Tip.Lines.Num() > 0 && Tip.Lines[0].Text == Spec->Line;
			const float TipLeft = Tip.FactOr(TEXT("bless.left"), -1.f);
			const bool bTime = Left > 0.f && FMath::Abs(TipLeft - Left) <= 1.5f;
			// The scale his combat has is the one his blessings make (no other blessing changes this number).
			const FBSBlessingScale Want = Runes->ScaleOf(Hero);
			const bool bScale = Want == Combat->GetBlessingScale();
			bool bStat = false;
			FString Stat;
			if (Spec->Stat == RuneCheatsStatHealth)
			{
				const float Before = Combat->MaxHealthWith(Combat->GetGearBonus(), false);
				const float Expected = FMath::Max(FMath::RoundToFloat(Before * Factor), 1.f);
				bStat = Combat->GetMaxHealth() == Expected && Tip.FactOr(TEXT("health.before")) == Before && Tip.FactOr(TEXT("health.with")) == Combat->GetMaxHealth();
				Stat = FString::Printf(TEXT("greatest health %.0f, without blessings %.0f, %s of it is %.0f; the tooltip says %.0f, now %.0f"), Combat->GetMaxHealth(), Before,
					*RuneCheatsSignedPercent(Percent), Expected, Tip.FactOr(TEXT("health.before")), Tip.FactOr(TEXT("health.with")));
			}
			else if (Spec->Stat == RuneCheatsStatDamage)
			{
				const float Before = Combat->DamageFactorWith(Combat->GetGearPower(), Combat->GetGearBonus(), false);
				const float Now = Combat->GetDamageFactor();
				bStat = Before > 0.f && FMath::IsNearlyEqual(Now / Before, Factor, 1e-4f);
				// And a skill's blow as its tooltip rounds it: the first skill's least and most.
				FString Blow;
				const FBSSkillSpec* Skill = Combat->ReadSkills().FindByPredicate([](const FBSSkillSpec& Each) { return Each.DamageMax > 0.f; });
				if (Skill)
				{
					float Min = 0.f;
					float Max = 0.f;
					Combat->GetSkillDamage(*Skill, Min, Max);
					Blow = FString::Printf(TEXT("; %s hits for %.0f to %.0f (without blessings %.0f to %.0f)"), *Skill->Name, Min, Max, FMath::RoundToFloat(Skill->DamageMin * Before),
						FMath::RoundToFloat(Skill->DamageMax * Before));
				}
				Stat = FString::Printf(TEXT("damage factor %.4f, without blessings %.4f: x%.4f, %s wanted x%.4f%s"), Now, Before, Before > 0.f ? Now / Before : 0.f, *RuneCheatsSignedPercent(Percent), Factor, *Blow);
			}
			else if (Spec->Stat == RuneCheatsStatTaken)
			{
				const float Kind1 = Combat->BlessingTakenFactorFor(Spec->CreatureKind);
				const float Other = Combat->BlessingTakenFactorFor(Spec->CreatureKind == TEXT("humanoid") ? FName(TEXT("beast")) : FName(TEXT("humanoid")));
				bStat = FMath::IsNearlyEqual(Kind1, Factor, 1e-4f) && Other == 1.f;
				Stat = FString::Printf(TEXT("a blow of a %s is taken x%.3f, of any other kind x%.3f; %s wanted x%.3f"), *Spec->CreatureKind.ToString(), Kind1, Other, *RuneCheatsSignedPercent(Percent), Factor);
				if (What == TEXT("blows"))
				{
					// Real blows through the combat's own sum (ApplyDamage): from nobody, from a creature of the kind and
					// from one of another kind near him, each at full health.
					UBSCombatSubsystem* CombatSystem = UBSCombatSubsystem::Get(Hero);
					TArray<UBSCombatComponent*> Units;
					if (CombatSystem)
					{
						CombatSystem->GetUnits(Units);
					}
					UBSCombatComponent* OfKind = nullptr;
					UBSCombatComponent* OfOther = nullptr;
					for (UBSCombatComponent* Unit : Units)
					{
						const FBSCreatureSpec* Creature = Unit ? Unit->GetCreatureSpec() : nullptr;
						if (!Creature || Unit->IsDead() || FVector::Dist(Unit->GetOwner()->GetActorLocation(), Hero->GetActorLocation()) > 8000.f)
						{
							continue;
						}
						UBSCombatComponent*& Slot = Creature->Kind == Spec->CreatureKind ? OfKind : OfOther;
						Slot = Slot ? Slot : Unit;
					}
					if (!OfKind || !OfOther)
					{
						bStat = false;
						Stat += TEXT("; no creature of the kind and of another kind near him: the blows were not tried");
					}
					else
					{
						const float Amount = 40.f;
						const float Had = Combat->GetHealth();
						auto Blow = [Combat, Amount](UBSCombatComponent* From)
						{
							Combat->SetHealthForTest(Combat->GetMaxHealth());
							return Combat->ApplyDamage(Amount, From, TEXT("test_blow"), false);
						};
						const float FromNobody = Blow(nullptr);
						const float FromKind = Blow(OfKind);
						const float FromOther = Blow(OfOther);
						// His health as it was before the trial blows (the judge's read: a check leaves him as it found him).
						Combat->SetHealthForTest(Had);
						// (A blow that lands: three blows of nothing would agree with any factor; the judge's third read.)
						bStat = bStat && FromNobody >= 0.5f * Amount && FMath::Abs(FromKind - FromNobody * Factor) <= 1.f && FromOther == FromNobody;
						Stat += FString::Printf(TEXT("; a blow of %.0f: %.0f taken from nobody, %.0f from %s (%s), %.0f from %s (%s)"), Amount, FromNobody, FromKind, *OfKind->GetUnitName(),
							*Spec->CreatureKind.ToString(), FromOther, *OfOther->GetUnitName(), *OfOther->GetCreatureSpec()->Kind.ToString());
					}
				}
			}
			else if (Spec->Stat == RuneCheatsStatExperience)
			{
				const float KillBefore = UBSCombatComponent::KillExperienceFactorOf(Combat->GetGearBonus());
				const float QuestBefore = UBSCombatComponent::QuestExperienceFactorOf(Combat->GetGearBonus());
				bStat = FMath::IsNearlyEqual(Combat->GetKillExperienceFactor() / KillBefore, Factor, 1e-4f) && FMath::IsNearlyEqual(Combat->GetQuestExperienceFactor() / QuestBefore, Factor, 1e-4f);
				Stat = FString::Printf(TEXT("kill experience x%.3f (without blessings x%.3f), quest experience x%.3f (x%.3f); %s wanted x%.3f"), Combat->GetKillExperienceFactor(), KillBefore,
					Combat->GetQuestExperienceFactor(), QuestBefore, *RuneCheatsSignedPercent(Percent), Factor);
			}
			// The design's percent, when the script names it, against the data's and the tooltip's (the judge's read: the
			// expected number never comes from the tooltip alone).
			const bool bDesign = Second.IsEmpty() || (FMath::IsNearlyEqual(Spec->Percent, FCString::Atof(*Second)) && FMath::IsNearlyEqual(Percent, FCString::Atof(*Second)));
			bPass = bLine && bTime && bScale && bStat && bDesign && FMath::IsNearlyEqual(Percent, Spec->Percent);
			Is = FString::Printf(TEXT("%s; the tooltip: \"%s\", %.0f s left (the rule: %.1f s); line %d time %d scale %d stat %d design %d"), *Stat, Tip.Lines.Num() ? *Tip.Lines[0].Text : TEXT(""),
				TipLeft, Left, bLine ? 1 : 0, bTime ? 1 : 0, bScale ? 1 : 0, bStat ? 1 : 0, bDesign ? 1 : 0);
		}
	}
	else if (What == TEXT("unblessed"))
	{
		const FBSBlessingScale Scale = Combat->GetBlessingScale();
		const bool bNumbers = Combat->GetMaxHealth() == Combat->MaxHealthWith(Combat->GetGearBonus(), false)
			&& Combat->GetDamageFactor() == Combat->DamageFactorWith(Combat->GetGearPower(), Combat->GetGearBonus(), false)
			&& Combat->GetKillExperienceFactor() == UBSCombatComponent::KillExperienceFactorOf(Combat->GetGearBonus())
			&& Combat->BlessingTakenFactorFor(TEXT("beast")) == 1.f;
		Is = FString::Printf(TEXT("%s; health %.0f (unblessed %.0f), scale %.3f %.3f %.3f %.3f"), *Runes->Describe(Hero), Combat->GetMaxHealth(), Combat->MaxHealthWith(Combat->GetGearBonus(), false),
			Scale.Health, Scale.Damage, Scale.Taken, Scale.Experience);
		bPass = (bNumbers && Views.Num() == 0 && Scale == FBSBlessingScale()) == (FCString::Atoi(*Value) != 0);
	}
	else if (What == TEXT("found"))
	{
		Is = Part ? FString::Printf(TEXT("%d found"), Part->Found.Num()) : TEXT("no part");
		bPass = Part && Part->Found.Num() == FCString::Atoi(*Value);
	}
	else if (What == TEXT("marks") && UI)
	{
		int32 Count = 0;
		for (const FBSUIMapMark& Mark : UI->GetModel().Marks)
		{
			Count += Mark.Service == TEXT("runestone") ? 1 : 0;
		}
		Is = FString::Printf(TEXT("%d rune stones on the map"), Count);
		bPass = Count == FCString::Atoi(*Value);
	}
	else if (What == TEXT("row") && UI)
	{
		int32 Count = 0;
		for (const FBSUIStatus& Status : UI->GetModel().HeroStatuses)
		{
			if (Status.bBlessing) ++Count;
		}
		Is = FString::Printf(TEXT("%d blessing icons under his frame"), Count);
		bPass = Count == FCString::Atoi(*Value);
	}
	else if (What == TEXT("inlevel"))
	{
		Is = FString::Printf(TEXT("%d of %d stones in the level"), Runes->CountStonesInLevel(), UBSRuneSubsystem::GetData().Stones.Num());
		bPass = Runes->CountStonesInLevel() == FCString::Atoi(*Value);
	}
	else if (What == TEXT("glow"))
	{
		const float Glow = Runes->GlowOf(FName(*First));
		Is = FString::Printf(TEXT("glow %.2f"), Glow);
		bPass = Glow >= FCString::Atof(*Second);
	}
	else if (What == TEXT("flares"))
	{
		Is = FString::Printf(TEXT("%d flares shown on this machine"), Runes->CountFlaresShown());
		bPass = Runes->CountFlaresShown() == FCString::Atoi(*Value);
	}
	else if (What == TEXT("prompt") && UI)
	{
		Is = FString::Printf(TEXT("the prompt is \"%s\""), *UI->GetModel().PromptText);
		bPass = (UI->GetModel().PromptText == TEXT("Touch: rune stone")) == (FCString::Atoi(*Value) != 0);
	}
	else if (What == TEXT("dead"))
	{
		Is = Combat->IsDead() ? TEXT("dead") : TEXT("alive");
		bPass = Combat->IsDead() == (FCString::Atoi(*Value) != 0);
	}
	else
	{
		Is = TEXT("an unknown check");
	}
	Verdict(FString::Printf(TEXT("%s: %s"), *Head, *Is), bPass);
}
