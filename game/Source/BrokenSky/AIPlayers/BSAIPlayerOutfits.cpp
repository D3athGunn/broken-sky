// What the AI players wear of the armour (armour-light-001, piece C3): a count and a check. The outfits themselves are
// put on by the gear lane's UBSWornComponent::DressAsCrowd from the +CrowdSets= and +CrowdWear= rows that
// game/Tools/Heroes/hero_rows.py writes from design/armour_crowd.json (lane light's numbers); this file only reads the
// worn lists (a component, no Cast) and those rows.

#include "BSAIPlayerCheats.h"
#include "BSGameSettings.h"
#include "BSHeroCharacter.h"
#include "BSItemSubsystem.h"
#include "Gear/BSWornComponent.h"
#include "BrokenSky.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	// Fewer AI players in bodies than this and the shares say little: the check says so.
	constexpr int32 MinCounted = 30;
	// How far a share may stray from the rows' own: this many standard deviations of a share of that many people.
	constexpr float Deviations = 3.f;

	struct FLevelCount
	{
		int32 People = 0, Whole = 0, Mixed = 0, Partial = 0, Bare = 0, Cloak = 0;
		int32 Tiers[4] = {0, 0, 0, 0};
	};

	// What each AI player wore at the last count with Expect 1, by name: the next such count compares (same dice).
	TMap<FString, FString> LastOutfits;

	float Leeway(float Share, int32 Count)
	{
		return Count > 0 ? Deviations * FMath::Sqrt(FMath::Max(Share * (1.f - Share), 0.01f) / Count) : 1.f;
	}
}

void UBSAIPlayerCheats::BSAIOutfits(const FString& Label, int32 Expect)
{
	UWorld* World = GetWorld();
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	const UBSWornSettings* Rows = UBSWornSettings::Get();
	if (!World || !Items || !Rows)
	{
		return;
	}
	static const FName AIPlayerTag(TEXT("AIPlayer"));
	static const EBSEquipSlot Places[] = {EBSEquipSlot::Chest, EBSEquipSlot::Hands, EBSEquipSlot::Legs, EBSEquipSlot::Feet};
	constexpr int32 NumPlaces = 4;

	// The cloaks the crowd's rows may put on an AI player of a level (+CrowdWear=
	// with OneOf, from FromLevel to ToLevel: no cloak at level 1, each cloak from its item level; lane light's C3), and
	// their share.
	float CloakShare = 0.f;
	auto CloaksAt = [Rows, &CloakShare](int32 Level)
	{
		TSet<FName> Out;
		for (const FBSCrowdWear& Row : Rows->CrowdWear)
		{
			if (Row.OneOf.Num() > 0 && Level >= Row.FromLevel && Level <= Row.ToLevel)
			{
				Out.Append(Row.OneOf);
				CloakShare = Row.Share;
			}
		}
		return Out;
	};
	int32 CloakRoom = 0, CloakInRoom = 0;
	// Whether a piece may be worn at a level: one of the rows that holds it reaches that level.
	auto InBand = [Rows](FName ItemId, int32 Level)
	{
		for (const FBSCrowdSet& Set : Rows->CrowdSets)
		{
			if (Set.Items.Contains(ItemId) && Level >= Set.FromLevel && Level <= Set.ToLevel)
			{
				return true;
			}
		}
		return false;
	};

	TMap<int32, FLevelCount> ByLevel;
	FLevelCount All;
	TArray<FString> Over, OutOfBand, CloakOver, StrangeCloaks, BareNames, PartNames;
	TMap<FString, FString> Outfits;
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		const UBSWornComponent* Worn = It->ActorHasTag(AIPlayerTag) ? It->FindComponentByClass<UBSWornComponent>() : nullptr;
		if (!Worn)
		{
			continue;
		}
		const FBSHeroIdentity& Who = It->Identity;
		const FString Name = Who.Name.IsEmpty() ? It->GetName() : Who.Name;
		FLevelCount& Mine = ByLevel.FindOrAdd(Who.Level);
		TSet<FName> Sets;
		TArray<FString> Outfit;
		int32 Pieces = 0;
		for (const EBSEquipSlot Place : Places)
		{
			const FName ItemId = Worn->GetWorn(Place);
			Outfit.Add(ItemId.ToString());
			const FBSItemSpec* Spec = ItemId.IsNone() ? nullptr : Items->FindItem(ItemId);
			if (!Spec || Spec->ArmourSet.IsNone())
			{
				continue;
			}
			++Pieces;
			Sets.Add(Spec->ArmourSet);
			const int32 Tier = FMath::Clamp(Spec->Tier, 0, 3);
			++Mine.Tiers[Tier];
			++All.Tiers[Tier];
			const FString Piece = FString::Printf(TEXT("%s (level %d) %s (level %d)"), *Name, Who.Level, *ItemId.ToString(), Spec->Level);
			if (!InBand(ItemId, Who.Level))
			{
				OutOfBand.Add(Piece);
			}
			if (Spec->Level > Who.Level)
			{
				Over.Add(Piece);
			}
		}
		const FName Cloak = Worn->GetWorn(EBSEquipSlot::Back);
		Outfit.Add(Cloak.ToString());
		const FBSItemSpec* CloakSpec = Cloak.IsNone() ? nullptr : Items->FindItem(Cloak);
		const bool bCloak = !Cloak.IsNone();
		const TSet<FName> CloaksHere = CloaksAt(Who.Level);
		if (CloaksHere.Num() > 0)
		{
			++CloakRoom;
			CloakInRoom += bCloak ? 1 : 0;
		}
		if (bCloak && !CloaksHere.Contains(Cloak))
		{
			StrangeCloaks.Add(FString::Printf(TEXT("%s (level %d) %s"), *Name, Who.Level, *Cloak.ToString()));
		}
		if (CloakSpec && CloakSpec->Level > Who.Level)
		{
			CloakOver.Add(FString::Printf(TEXT("%s (level %d) %s (level %d)"), *Name, Who.Level, *Cloak.ToString(), CloakSpec->Level));
		}
		for (FLevelCount* Count : {&Mine, &All})
		{
			++Count->People;
			Count->Cloak += bCloak ? 1 : 0;
			Count->Bare += Pieces == 0 ? 1 : 0;
			Count->Partial += (Pieces > 0 && Pieces < NumPlaces) ? 1 : 0;
			Count->Whole += (Pieces == NumPlaces && Sets.Num() == 1) ? 1 : 0;
			Count->Mixed += (Pieces == NumPlaces && Sets.Num() > 1) ? 1 : 0;
		}
		if (Pieces == 0)
		{
			BareNames.Add(FString::Printf(TEXT("%s (level %d)"), *Name, Who.Level));
		}
		else if (Pieces < NumPlaces)
		{
			PartNames.Add(FString::Printf(TEXT("%s (level %d: %s)"), *Name, Who.Level, *FString::Join(Outfit, TEXT(" "))));
		}
		Outfits.Add(Name, FString::Join(Outfit, TEXT(" ")));
	}
	ByLevel.KeySort([](int32 A, int32 B) { return A < B; });
	TArray<FString> Lines;
	for (const TPair<int32, FLevelCount>& Pair : ByLevel)
	{
		const FLevelCount& C = Pair.Value;
		Lines.Add(FString::Printf(TEXT("level %d: %d (whole %d, mixed %d, part %d, bare %d; cloak %d; pieces ordinary %d, medium %d, unique %d)"),
			Pair.Key, C.People, C.Whole, C.Mixed, C.Partial, C.Bare, C.Cloak, C.Tiers[1], C.Tiers[2], C.Tiers[3]));
	}
	const int32 Dressed = All.Whole + All.Mixed;
	const float Mixed = Dressed > 0 ? static_cast<float>(All.Mixed) / Dressed : 0.f;
	// the share of those whose level has a cloak row
	const float Cloaks = CloakRoom > 0 ? static_cast<float>(CloakInRoom) / CloakRoom : 0.f;
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIOutfits %s: %d AI players in bodies; whole sets %d, mixed %d (%.0f%% of those in four pieces), part %d, bare %d; in a cloak %d (%d of the %d at levels with a cloak row, %.0f%%); pieces ordinary %d, medium %d, unique %d; pieces above their wearer's level %d, outside their set's levels %d; cloaks above it %d%s"),
		*Label, All.People, All.Whole, All.Mixed, 100.f * Mixed, All.Partial, All.Bare, All.Cloak, CloakInRoom, CloakRoom, 100.f * Cloaks, All.Tiers[1], All.Tiers[2], All.Tiers[3], Over.Num(),
		OutOfBand.Num(), CloakOver.Num(), CloakOver.Num() > 0 ? *(TEXT(" (") + FString::Join(CloakOver, TEXT(", ")) + TEXT(")")) : TEXT(""));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIOutfits %s by level: %s"), *Label, *FString::Join(Lines, TEXT("; ")));
	if (Expect == 0)
	{
		return;
	}
	bool bOk = true;
	auto Fail = [&bOk, &Label](const FString& What)
	{
		bOk = false;
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIOutfits %s: %s"), *Label, *What);
	};
	if (All.People < MinCounted)
	{
		Fail(FString::Printf(TEXT("only %d AI players in bodies, fewer than %d to check"), All.People, MinCounted));
	}
	if (Over.Num() > 0)
	{
		Fail(FString::Printf(TEXT("a piece above its wearer's level: %s"), *FString::Join(Over, TEXT(", "))));
	}
	if (OutOfBand.Num() > 0)
	{
		Fail(FString::Printf(TEXT("a piece at a level no +CrowdSets= row of its set reaches: %s"), *FString::Join(OutOfBand, TEXT(", "))));
	}
	if (BareNames.Num() > 0)
	{
		Fail(FString::Printf(TEXT("in no armour: %s"), *FString::Join(BareNames, TEXT(", "))));
	}
	if (PartNames.Num() > 0)
	{
		Fail(FString::Printf(TEXT("in part of an outfit (chest hands legs feet back): %s"), *FString::Join(PartNames, TEXT(", "))));
	}
	if (StrangeCloaks.Num() > 0)
	{
		Fail(FString::Printf(TEXT("a cloak no crowd row gives at its wearer's level: %s"), *FString::Join(StrangeCloaks, TEXT(", "))));
	}
	if (CloakOver.Num() > 0)
	{
		Fail(FString::Printf(TEXT("a cloak above its wearer's level: %s"), *FString::Join(CloakOver, TEXT(", "))));
	}
	const float MixedLeeway = Leeway(Rows->CrowdMixedShare, Dressed);
	const float CloakLeeway = Leeway(CloakShare, CloakRoom);
	if (All.People >= MinCounted && (FMath::Abs(Mixed - Rows->CrowdMixedShare) > MixedLeeway || FMath::Abs(Cloaks - CloakShare) > CloakLeeway))
	{
		Fail(FString::Printf(TEXT("mixed %.2f (the rows' %.2f, leeway %.2f) and cloaks %.2f (the rows' %.2f, leeway %.2f)"),
			Mixed, Rows->CrowdMixedShare, MixedLeeway, Cloaks, CloakShare, CloakLeeway));
	}
	// The same dice: each AI player counted last time wears what he wore then.
	if (LastOutfits.Num() > 0)
	{
		TArray<FString> Changed;
		int32 Compared = 0;
		for (const TPair<FString, FString>& Pair : Outfits)
		{
			if (const FString* Before = LastOutfits.Find(Pair.Key))
			{
				++Compared;
				if (*Before != Pair.Value)
				{
					Changed.Add(FString::Printf(TEXT("%s (%s, now %s)"), *Pair.Key, **Before, *Pair.Value));
				}
			}
		}
		if (Changed.Num() > 0)
		{
			Fail(FString::Printf(TEXT("dressed again, %d of %d wear something else: %s"), Changed.Num(), Compared, *FString::Join(Changed, TEXT(", "))));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIOutfits %s: %d of them as at the last count, %d changed"), *Label, Compared - Changed.Num(), Changed.Num());
	}
	LastOutfits = MoveTemp(Outfits);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIOutfits %s: checked (%s)"), *Label, bOk ? TEXT("yes") : TEXT("no"));
}
