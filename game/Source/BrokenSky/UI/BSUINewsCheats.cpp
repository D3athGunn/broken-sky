// The test commands of the HUD's news (BSUINews.h): the title at the top (BSUITitleCheck), the zone's name under the
// minimap (BSUIZoneCheck), every picture an icon slot
// can ask for (BSUIIconCheck), and the toast looked at while it stands (BSUIToastLook). Design points 8, 13 and 14 of
// 3 Dec 2026. Members of UBSUICheats, declared in BSUICheats.h.

#include "BSUICheats.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSQuestSettings.h"
#include "BSQuestSubsystem.h"
#include "BSUINews.h"
#include "BSUISettings.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "GameFramework/Character.h"

void UBSUICheats::BSUITitleCheck()
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUITitleCheck: no interface"));
		return;
	}
	const int32 Problems = BSUICheckBanner(*Subsystem, true);
	if (Problems > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUITitleCheck: FAILED: the title lies on %d things it must keep clear of"), Problems);
	}
}

void UBSUICheats::BSUIZoneCheck(const FString& Region)
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIZoneCheck: no interface"));
		return;
	}
	const int32 Problems = BSUICheckZone(*Subsystem, Region.TrimStartAndEnd());
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIZoneCheck: %s"), Problems > 0 ? *FString::Printf(TEXT("%d problem(s)"), Problems) : TEXT("clean"));
}

void UBSUICheats::BSUIIconCheck()
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem || !Subsystem->GetRoot().IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIIconCheck: no HUD: nothing was checked"));
		return;
	}
	FBSUIStyle& Style = Subsystem->GetStyle();
	const UBSUISettings* Config = UBSUISettings::Get();
	const FBSUIModel& Model = Subsystem->GetModel();

	// Every slot that can ask for a picture, by the picture it asks for.
	TMap<FName, TArray<FString>> Asked;
	auto Ask = [&Asked](const FString& What, FName Piece) { Asked.FindOrAdd(Piece).Add(What); };

	// Items (the bag, the character window, the shop, quest rewards, the loot toast): the icon the interface chose.
	TMap<FName, TArray<FString>> ItemsByIcon;
	TArray<FString> ByKind;
	for (const TPair<FName, FBSUIItem>& Pair : Subsystem->GetBag().GetItems())
	{
		const FBSUIItem& Item = Pair.Value;
		Ask(FString::Printf(TEXT("item %s"), *Item.Id.ToString()), Item.Icon);
		ItemsByIcon.FindOrAdd(Item.Icon).Add(Item.Id.ToString());
		if (!Config->ItemIcons.Contains(Item.Id))
		{
			ByKind.Add(FString::Printf(TEXT("%s (%s: %s)"), *Item.Id.ToString(), *Item.Kind.ToString(), *Item.Icon.ToString()));
		}
	}
	Ask(TEXT("an item the bag does not know (bag, shop, rewards, loot toast)"), TEXT("icon_ui_bag"));

	// Skills (the action bar, the trainer, the toast of a skill learned).
	for (const TPair<FName, FName>& Pair : Config->SkillIcons)
	{
		Ask(FString::Printf(TEXT("skill %s"), *Pair.Key.ToString()), Pair.Value);
	}
	Ask(TEXT("a skill with no icon of its own"), Config->DefaultSkillIcon);
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr)
	{
		TArray<FBSSkillView> Views;
		Player->GetSkillViews(Views);
		FString StandIns;
		for (const FBSSkillView& View : Views)
		{
			if (!Config->SkillIcons.Contains(View.Spec.Id))
			{
				StandIns += (StandIns.IsEmpty() ? TEXT("") : TEXT(", ")) + View.Spec.Id.ToString();
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconCheck: the hero's class skills with the stand-in %s: %s"), *Config->DefaultSkillIcon.ToString(), StandIns.IsEmpty() ? TEXT("none") : *StandIns);
	}

	// Mounts: the small bar's two buttons and the paddock's rows (icon_<design id>, else the mount button's).
	Ask(TEXT("the mount button"), Model.MountSlot.Icon);
	Ask(TEXT("the glider button"), Model.GliderSlot.Icon);
	Ask(TEXT("a paddock row with no icon of its own"), TEXT("icon_ui_mount"));
	if (const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this))
	{
		TArray<FBSQuestMountChoice> Choices;
		Quests->GetMountChoices(Choices);
		for (const FBSQuestMountChoice& Choice : Choices)
		{
			const FName Own(*(TEXT("icon_") + Choice.DesignId.ToString()));
			if (Style.HasPiece(Own))
			{
				Ask(FString::Printf(TEXT("paddock row %s"), *Choice.DesignId.ToString()), Own);
			}
			else
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconCheck: paddock row %s has no icon of its own (%s): icon_ui_mount stands in"), *Choice.DesignId.ToString(), *Own.ToString());
			}
		}
	}

	// The toasts' own pictures (BSUICombat, BSUITrade, BSQuestSubsystem, BSUICheats) and the creatures' (followers).
	Ask(TEXT("toast: You have died"), TEXT("icon_ui_inn"));
	Ask(TEXT("toast: A new skill waits"), TEXT("icon_ui_trainer"));
	Ask(TEXT("toast: a quest accepted, completed, a led one lost, back on the Leap"), UBSQuestSettings::Get()->ToastIcon);
	Ask(TEXT("toast: BSUIToast (a viewpoint)"), TEXT("icon_ui_viewpoint"));
	for (const TPair<FName, FName>& Pair : Config->CreatureIcons)
	{
		Ask(FString::Printf(TEXT("toast: %s is with you again"), *Pair.Key.ToString()), Pair.Value);
	}

	// Portraits: every race and sex of the design (UBSUISubsystem::PortraitFor), the creatures', the fallback.
	for (const TPair<FName, FString>& Race : Config->RaceLines)
	{
		const FString Id = Race.Key.ToString().ToLower().Replace(TEXT(" "), TEXT("_"));
		for (const TCHAR* Sex : { TEXT("f"), TEXT("m") })
		{
			Ask(FString::Printf(TEXT("portrait of a %s (%s)"), *Id, Sex), FName(*FString::Printf(TEXT("portrait_%s_%s"), *Id, Sex)));
		}
	}
	Ask(TEXT("a creature's portrait"), Config->CreaturePortrait);
	Ask(TEXT("a portrait the kit has not (the fallback)"), Config->PortraitFallback);

	// The menu's round buttons (SBSHudWindows.cpp, MenuButtons) and the frames round every icon.
	for (const TCHAR* Button : { TEXT("icon_ui_character"), TEXT("icon_ui_quests"), TEXT("icon_ui_map"), TEXT("icon_ui_bag"), TEXT("icon_ui_settings") })
	{
		Ask(TEXT("a menu button"), Button);
	}
	for (const TCHAR* Frame : { TEXT("slot_normal"), TEXT("slot_empty"), TEXT("slot_line"), TEXT("slot_line_hover"), TEXT("icon_lock"), TEXT("ring_portrait_76"),
		TEXT("ring_portrait_60"), TEXT("ring_portrait_40"), TEXT("ring_button_44") })
	{
		Ask(TEXT("an icon's frame"), Frame);
	}

	// And every piece of the kit (the map's pips and markers, the service icons, the plates), and any unknown id
	// something asked for since the game began (it is drawn as a plain box).
	TArray<FName> Known;
	Style.GetPieceIds(Known);
	for (const FName Id : Known)
	{
		Ask(TEXT("the kit"), Id);
	}

	int32 Problems = 0;
	int32 Slots = 0;
	TArray<FString> Unused;
	for (const TPair<FName, TArray<FString>>& Pair : Asked)
	{
		Slots += Pair.Value.Num();
		// An item's picture reaches the screen only through an item (each item's was asked for above): one that only the
		// kit lists is used by nothing yet. Not imported, it is no fault until an item takes it (a plain line below).
		if (Pair.Value.Num() == 1 && Pair.Value[0] == TEXT("the kit") && Pair.Key.ToString().StartsWith(TEXT("icon_item_"))
			&& Style.HasPiece(Pair.Key) && Style.Piece(Pair.Key).Source == EBSUIPieceSource::File)
		{
			Unused.Add(Pair.Key.ToString());
			continue;
		}
		FString Why;
		if (Pair.Key.IsNone())
		{
			Why = TEXT("no icon at all: an empty slot");
		}
		else if (!Style.HasPiece(Pair.Key))
		{
			Why = TEXT("not in the kit's manifest (ui_kit.json)");
		}
		else
		{
			const FBSUIPiece& Piece = Style.Piece(Pair.Key);
			if (Piece.Source == EBSUIPieceSource::File)
			{
				Why = TEXT("drawn from its PNG file: not imported, a packaged game draws a plain box (Tools/UI/ue_import_ui.py)");
			}
			else if (Piece.Source != EBSUIPieceSource::Asset)
			{
				Why = Piece.File.IsEmpty() ? TEXT("not in the kit's manifest (ui_kit.json): drawn as a plain box") : TEXT("no picture (no asset, no file): drawn as a plain box");
			}
		}
		if (Why.IsEmpty())
		{
			continue;
		}
		++Problems;
		const int32 Shown = FMath::Min(Pair.Value.Num(), 6);
		FString Who;
		for (int32 Index = 0; Index < Shown; ++Index)
		{
			Who += (Index == 0 ? TEXT("") : TEXT(", ")) + Pair.Value[Index];
		}
		if (Pair.Value.Num() > Shown)
		{
			Who += FString::Printf(TEXT(" and %d more"), Pair.Value.Num() - Shown);
		}
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIIconCheck: '%s': %s; asked for by %s"), *Pair.Key.ToString(), *Why, *Who);
	}

	UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconCheck: %d item pictures in the kit that no item uses, not imported (import them, Tools/UI/ue_import_ui.py, before an item takes one): %s"),
		Unused.Num(), Unused.IsEmpty() ? TEXT("none") : *FString::Join(Unused, TEXT(", ")));
	// The stand-ins, for the record (not faults): items with their kind's picture, and pictures several items share.
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconCheck: %d items with no picture of their own, their kind's instead: %s"), ByKind.Num(), ByKind.IsEmpty() ? TEXT("none") : *FString::Join(ByKind, TEXT(", ")));
	for (const TPair<FName, TArray<FString>>& Pair : ItemsByIcon)
	{
		if (Pair.Value.Num() > 1)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconCheck: %s is shared by %d items: %s"), *Pair.Key.ToString(), Pair.Value.Num(), *FString::Join(Pair.Value, TEXT(", ")));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconCheck: %d slots asking for %d pictures (%d pieces in the kit): %d problems"), Slots, Asked.Num(), Known.Num(), Problems);
	if (Problems > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIIconCheck: FAILED: %d pictures would show as an empty slot or a plain box"), Problems);
	}
}

void UBSUICheats::BSUIToastLook(FName What, const FString& Word)
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIToastLook: no interface"));
		return;
	}
	const FString Mode = What.IsNone() ? FString(TEXT("look")) : What.ToString().ToLower();
	if (Mode == TEXT("reset"))
	{
		ToastLookTitle.Reset();
		ToastLookLine.Reset();
		ToastLookStart = -1000.0;
		ToastLooks = 0;
		ToastLookRestarts = 0;
		ToastLookChanges = 0;
		ToastLookGaps = 0;
		ToastLookOthers = 0;
		ToastLookAfter.Reset();
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIToastLook: forgotten"));
		return;
	}
	if (Mode == TEXT("expect"))
	{
		const FString* Came = ToastLookAfter.FindByPredicate([&Word](const FString& Each) { return !Word.IsEmpty() && Each.Contains(Word); });
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIToastLook: %d looks saw the death's notice '%s'; while he lay dead it was gone %d times, another toast was over it %d times, it began again %d times; its line changed %d times under the same start; after he stood: %s"),
			ToastLooks, *ToastLookTitle, ToastLookGaps, ToastLookOthers, ToastLookRestarts, ToastLookChanges,
			ToastLookAfter.IsEmpty() ? TEXT("no toast") : *FString::Join(ToastLookAfter, TEXT(" | ")));
		const TCHAR* Fault = ToastLooks < 2 ? TEXT("fewer than two looks saw the death's notice: nothing was proved")
			: ToastLookRestarts > 0 ? TEXT("the death's notice began again while he lay dead (it blinks)")
			: ToastLookGaps > 0 ? TEXT("the death's notice was gone at a look while he lay dead (it went and came back)")
			: ToastLookOthers > 0 ? TEXT("another toast stood over the death's notice while he lay dead")
			: ToastLookChanges < 1 ? TEXT("its line never changed while it stood: the countdown was not proved")
			: Word.IsEmpty() ? TEXT("no word given for the toast that waits (BSUIToastLook expect <word>)")
			: !Came ? TEXT("the toast that waited was not seen after he stood")
			: nullptr;
		if (Fault)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSUIToastLook: FAILED: %s"), Fault);
		}
		return;
	}

	const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Subsystem->GetHero());
	if (!Unit)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIToastLook: the hero has no combat part: dead or alive cannot be told"));
		return;
	}
	const bool bDead = Unit->IsDead();
	const FBSUIModel& Model = Subsystem->GetModel();
	const float Elapsed = static_cast<float>(Model.Now - Model.ToastStart);
	const bool bToast = !Model.ToastTitle.IsEmpty() && Elapsed >= 0.f && Elapsed < Model.ToastSeconds + 0.4f;
	const float Alpha = bToast ? FMath::Clamp(Elapsed / 0.15f, 0.f, 1.f) * (1.f - FMath::Clamp((Elapsed - Model.ToastSeconds) / 0.4f, 0.f, 1.f)) : 0.f;
	if (bToast)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIToastLook: %s: '%s': '%s', begun %.2f s ago (at %.2f), its time %.1f s, its strength %.2f"),
			bDead ? TEXT("dead") : TEXT("standing"), *Model.ToastTitle, *Model.ToastLine, Elapsed, Model.ToastStart, Model.ToastSeconds, Alpha);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIToastLook: %s: no toast"), bDead ? TEXT("dead") : TEXT("standing"));
	}

	if (!bDead)
	{
		// He stands: the death's notice is closed, and what waited behind it comes now.
		if (bToast && !ToastLookTitle.IsEmpty())
		{
			const FString Seen = Model.ToastTitle + TEXT(": ") + Model.ToastLine;
			if (!ToastLookAfter.Contains(Seen))
			{
				ToastLookAfter.Add(Seen);
			}
		}
		return;
	}
	if (ToastLookTitle.IsEmpty())
	{
		// The first look while he lies dead that sees a toast takes it as the death's notice.
		if (bToast)
		{
			ToastLookTitle = Model.ToastTitle;
			ToastLookLine = Model.ToastLine;
			ToastLookStart = Model.ToastStart;
			++ToastLooks;
		}
		return;
	}
	if (!bToast)
	{
		++ToastLookGaps;
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIToastLook: the death's notice '%s' is gone while he lies dead"), *ToastLookTitle);
		return;
	}
	if (Model.ToastTitle != ToastLookTitle)
	{
		++ToastLookOthers;
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIToastLook: '%s' stands over the death's notice '%s' while he lies dead"), *Model.ToastTitle, *ToastLookTitle);
		return;
	}
	if (Model.ToastStart != ToastLookStart)
	{
		++ToastLookRestarts;
		UE_LOG(LogBrokenSky, Error, TEXT("BSUIToastLook: the death's notice '%s' began again since the last look (%.2f, then %.2f): it fades in and drops down again, a blink"),
			*Model.ToastTitle, ToastLookStart, Model.ToastStart);
		ToastLookStart = Model.ToastStart;
	}
	else if (Model.ToastLine != ToastLookLine)
	{
		++ToastLookChanges;
	}
	++ToastLooks;
	ToastLookLine = Model.ToastLine;
}
