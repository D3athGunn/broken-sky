// The rune stones in the interface (task runes-001): the blessings under the player's frame and their tooltips, and the
// stones he has found on the map. The rules are UBSRuneSubsystem's; the row is drawn by SBSBlessings (SBSHudBlessings.cpp).

#include "BSUISubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSRuneSubsystem.h"
#include "BSText.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** The piece when UBSUISettings::ServiceMarkerPieces has none for UIRunesService (it names it, for the map's legend). */
	const FName UIRunesMarkPiece(TEXT("marker_service_runestone"));
	const FName UIRunesService(TEXT("runestone"));
	const FName UIRunesStatHealth(TEXT("health_pct"));
	const FName UIRunesStatDamage(TEXT("damage_pct"));
	const FName UIRunesStatTaken(TEXT("taken_pct"));
	const FName UIRunesStatExperience(TEXT("xp_pct"));
	const FName UIRunesStatPower(TEXT("power_pct"));
}

void UBSUISubsystem::UpdateStatuses(AActor* Hero, AActor* Target)
{
	if (!Hero || Model.bTitle)
	{
		Model.HeroStatuses.Reset();
		Model.TargetStatuses.Reset();
		StatusHero.Reset();
		StatusTarget.Reset();
		return;
	}
	const bool bSameHero = Hero == StatusHero.Get();
	const bool bSameTarget = Target && Target == StatusTarget.Get();
	if (bSameHero && (bSameTarget || (!Target && !StatusTarget.IsValid() && Model.TargetStatuses.IsEmpty())) && Model.Now < NextStatusCheck
		&& NextStatusCheck - Model.Now <= 0.11) return;
	NextStatusCheck = Model.Now + 0.1;
	ReadStatuses(Hero, true, bSameHero, Model.HeroStatuses);
	if (Hero == Target)
	{
		Model.TargetStatuses = Model.HeroStatuses;
	}
	else
	{
		ReadStatuses(Target, false, bSameHero && bSameTarget, Model.TargetStatuses);
	}
	StatusHero = Hero;
	StatusTarget = Target;
}

void UBSUISubsystem::ReadStatuses(AActor* Actor, bool bPlayer, bool bAnnounce, TArray<FBSUIStatus>& Out)
{
	const UBSCombatComponent* Unit = Actor ? UBSCombatSubsystem::GetCombatOf(Actor) : nullptr;
	if (!Unit)
	{
		Out.Reset();
		return;
	}
	TArray<FBSCombatStatusView> Rows;
	Unit->GetStatuses(Rows);
	if (Rows.IsEmpty() && Out.IsEmpty()) return;

	TArray<FBSUIStatus> Current;
	Current.Reserve(Rows.Num());
	for (const FBSCombatStatusView& Row : Rows)
	{
		FBSUIStatus& One = Current.AddDefaulted_GetRef();
		One.Kind = Row.Kind;
		One.SkillId = Row.SkillId;
		One.Name = Row.Name;
		One.Does = Row.Does;
		One.Icon = Row.Icon;
		if (One.Icon.IsNone() && !One.SkillId.IsNone())
		{
			if (const FName* SkillPicture = UBSUISettings::Get()->SkillIcons.Find(One.SkillId))
			{
				One.Icon = *SkillPicture;
			}
		}
		One.Colour = Row.Colour;
		One.SecondsLeft = Row.SecondsLeft;
		One.SecondsTotal = Row.SecondsTotal;
		One.bHarmful = Row.bHarmful;
		One.bBlessing = Row.bBlessing;
	}
	Current.StableSort([](const FBSUIStatus& A, const FBSUIStatus& B) { return !A.bHarmful && B.bHarmful; });
	if (bAnnounce)
	{
		auto Changes = [this, Unit, bPlayer](const TArray<FBSUIStatus>& Check, const TArray<FBSUIStatus>& Against, bool bStart)
		{
			for (const FBSUIStatus& One : Check)
			{
				// The stone itself already tells this hero about a new blessing.
				if (bStart && bPlayer && One.bBlessing) continue;
				if (Against.ContainsByPredicate([&One](const FBSUIStatus& Other)
					{ return One.Kind == Other.Kind && One.SkillId == Other.SkillId; })) continue;
				const FString Line = bStart
					? BSFMT("{Unit} gains {Effect}.", { TEXT("Unit"), Unit->GetUnitName() }, { TEXT("Effect"), One.Name })
					: BSFMT("{Effect} ends on {Unit}.", { TEXT("Unit"), Unit->GetUnitName() }, { TEXT("Effect"), One.Name });
				AddChatLine(Line, bStart ? (One.bHarmful ? TEXT("hit.taken") : TEXT("hit.heal")) : TEXT("chat.system"), false);
			}
		};
		Changes(Out, Current, false);
		Changes(Current, Out, true);
	}
	Out = MoveTemp(Current);
}

bool UBSUISubsystem::BuildBlessingTooltip(FName Kind, FBSUITooltip& Out) const
{
	Out = FBSUITooltip();
	const ACharacter* Hero = GetHero();
	const UBSRuneSubsystem* Runes = Hero ? UBSRuneSubsystem::Get(Hero) : nullptr;
	const FBSRuneBlessingSpec* Spec = UBSRuneSubsystem::GetData().FindBlessing(Kind);
	const float Left = Runes ? Runes->SecondsLeft(Hero, Kind) : 0.f;
	if (!Spec || Left <= 0.f)
	{
		return false;
	}
	const UBSCombatComponent* Combat = UBSCombatSubsystem::GetCombatOf(Hero);
	Out.Key = FName(*FString::Printf(TEXT("blessing.%s"), *Kind.ToString()));
	Out.Title = Spec->Name;
	Out.TitleColor = TEXT("thread.300");
	// What it gives, in the data's words, as the stone's own line ("Greatest health +10%").
	Out.AddStrong(Spec->Line, TEXT("ivory"));
	Out.Fact(TEXT("bless.percent"), Spec->Percent);
	// What that is for him now: his number before and with it, where the blessing changes one number of his.
	if (Combat)
	{
		if (Spec->Stat == UIRunesStatHealth)
		{
			const float Before = Combat->MaxHealthWith(Combat->GetGearBonus(), false);
			const float With = Combat->MaxHealthWith(Combat->GetGearBonus(), true);
			Out.Add(BSFMT("Greatest health {Before}, now {With}", { TEXT("Before"), FMath::RoundToInt32(Before) }, { TEXT("With"), FMath::RoundToInt32(With) }));
			Out.Fact(TEXT("health.before"), Before);
			Out.Fact(TEXT("health.with"), With);
		}
		else if (Spec->Stat == UIRunesStatDamage)
		{
			Out.Add(BSLOC("On every blow, shot and spell of yours"));
		}
		else if (Spec->Stat == UIRunesStatTaken)
		{
			Out.Add(BSLOC("On every blow of a beast: boars, stags, wyrmlings and the like"));
		}
		else if (Spec->Stat == UIRunesStatExperience)
		{
			Out.Add(BSLOC("On the experience of every kill and every quest handed in"));
		}
		else if (Spec->Stat == UIRunesStatPower)
		{
			// Both numbers, as they are for him now: his damage and his healing, without it and with it.
			const float Damage = Combat->DamageFactorWith(Combat->GetGearPower(), Combat->GetGearBonus(), false);
			const float Heal = Combat->HealFactorWith(Combat->GetGearPower(), Combat->GetGearBonus(), false);
			Out.Add(BSLOC("On every blow, shot, spell and heal of yours"));
			Out.Fact(TEXT("power.damage"), Damage > 0.f ? Combat->GetDamageFactor() / Damage : 0.f);
			Out.Fact(TEXT("power.heal"), Heal > 0.f ? Combat->GetHealFactor() / Heal : 0.f);
		}
	}
	Out.Section();
	Out.AddPair(BSLOC("Time left"), UBSRuneSubsystem::TimeText(Left), TEXT("ivory.dim"), TEXT("ivory"));
	Out.Fact(TEXT("bless.left"), Left);
	if (!Spec->Note.IsEmpty())
	{
		// A drink's blessing (draughts.json): its own words, looked up where they are drawn.
		Out.Add(Spec->Note, TEXT("ivory.dim"), true);
	}
	else
	{
		Out.Add(BSLOC("A rune stone's blessing. Touching a stone of this blessing again starts its time anew; blessings of other kinds are added to it. It stays when you die."), TEXT("ivory.dim"), true);
	}
	return true;
}

void UBSUISubsystem::GatherRuneMarks()
{
	const ACharacter* Hero = GetHero();
	const UBSRuneSubsystem* Runes = Hero ? UBSRuneSubsystem::Get(Hero) : nullptr;
	const UBSRuneComponent* Part = Runes ? UBSRuneSubsystem::FindComponent(Hero) : nullptr;
	if (!Part || Part->Found.Num() == 0)
	{
		return;
	}
	const FBSRuneData& Data = UBSRuneSubsystem::GetData();
	const FName* Configured = UBSUISettings::Get()->ServiceMarkerPieces.Find(UIRunesService);
	const FName Piece = Configured ? *Configured : UIRunesMarkPiece;
	for (const FBSRuneStone& Stone : Data.Stones)
	{
		const FBSRuneBlessingSpec* Spec = Part->Found.Contains(Stone.Id) ? Data.FindBlessing(Stone.Kind) : nullptr;
		if (!Spec)
		{
			continue;
		}
		// A found stone: a small marker as a service's, with its blessing in the note.
		FBSUIMapMark Mark;
		Mark.World = FVector2f(static_cast<float>(Stone.Location.X), static_cast<float>(Stone.Location.Y));
		Mark.Kind = 2;
		Mark.Sign = EBSUIMapSign::Service;
		Mark.Piece = Piece;
		Mark.Service = UIRunesService;
		Mark.Key = Stone.Id;
		Mark.Name = BSLOC("Rune stone");
		Mark.Line = Spec->Name;
		Mark.More = BSFMT("{What}, for {Minutes} minutes", { TEXT("What"), Spec->Line }, { TEXT("Minutes"), FMath::RoundToInt32(Data.Seconds / 60.f) });
		Model.Marks.Add(MoveTemp(Mark));
	}
}
